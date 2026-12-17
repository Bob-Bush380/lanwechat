pub mod config;
pub mod db;
pub mod http_api;
pub mod state;
pub mod tls;
pub mod ws;

use std::net::SocketAddr;

use axum::routing::get;
use axum::Router;
use hyper::body::Incoming;
use hyper_util::rt::{TokioExecutor, TokioIo};
use hyper_util::server::conn::auto::Builder as AutoServerBuilder;
use tokio::net::TcpListener;
use tokio::task::JoinHandle;
use tokio_rustls::TlsAcceptor;
use tower::Service;
use tracing::{error, info, warn};

use crate::config::ServerConfig;
use crate::db::{BlobRecord, RelayDb};
use crate::state::AppState;

pub struct RunningRelayServer {
    pub local_addr: SocketAddr,
    pub cert_fingerprint: String,
    pub handle: JoinHandle<()>,
    /// Shared relay state (used by tests and cleanup helpers).
    pub state: std::sync::Arc<AppState>,
}

pub async fn start_relay_server(cfg: ServerConfig) -> anyhow::Result<RunningRelayServer> {
    if !cfg.bind_addr.is_ipv4() {
        anyhow::bail!("仅支持 IPv4 监听地址（当前: {}）", cfg.bind_addr);
    }
    std::fs::create_dir_all(&cfg.data_dir)?;

    let loaded_tls = tls::load_or_generate_tls(&cfg.data_dir)?;
    let db = RelayDb::open(&cfg.data_dir.join("relay.db"))?;
    let app_state = AppState::new(cfg.clone(), db, loaded_tls.cert_fingerprint_hex.clone())?;

    if cfg.enable_mdns {
        if let Err(e) = start_mdns_advertisement(&cfg, &loaded_tls.cert_fingerprint_hex) {
            warn!(error = %e, "mDNS advertisement failed to start (continuing without mDNS)");
        }
    }

    // Background janitor: expired blobs + stale offline envelopes.
    spawn_janitor(app_state.clone());

    let app: Router = http_api::api_router()
        .route("/ws/v1", get(ws::ws_handler))
        .with_state(app_state.clone());

    let listener = TcpListener::bind(cfg.bind_addr).await?;
    let local_addr = listener.local_addr()?;
    let tls_acceptor = TlsAcceptor::from(loaded_tls.server_config);
    let fp = loaded_tls.cert_fingerprint_hex.clone();

    info!(
        bind = %local_addr,
        fingerprint = %fp,
        "wechat-server (TLS 1.3 Blind Relay) listening"
    );

    let handle = tokio::spawn(async move {
        loop {
            let (tcp_stream, peer_addr) = match listener.accept().await {
                Ok(v) => v,
                Err(e) => {
                    error!(error = %e, "accept failed");
                    break;
                }
            };
            let acceptor = tls_acceptor.clone();
            let router = app.clone();

            tokio::spawn(async move {
                let tls_stream = match acceptor.accept(tcp_stream).await {
                    Ok(s) => s,
                    Err(e) => {
                        warn!(peer = %peer_addr, error = %e, "TLS handshake failed");
                        return;
                    }
                };

                let io = TokioIo::new(tls_stream);
                let svc = hyper::service::service_fn(move |req: hyper::Request<Incoming>| {
                    app_clone_call(router.clone(), req)
                });
                if let Err(e) = AutoServerBuilder::new(TokioExecutor::new())
                    .serve_connection_with_upgrades(io, svc)
                    .await
                {
                    error!(peer = %peer_addr, error = %e, "connection serve error");
                }
            });
        }
    });

    Ok(RunningRelayServer {
        local_addr,
        cert_fingerprint: fp,
        handle,
        state: app_state,
    })
}

async fn app_clone_call(
    mut router: Router,
    req: hyper::Request<Incoming>,
) -> Result<axum::response::Response, std::convert::Infallible> {
    router.call(req).await
}

fn start_mdns_advertisement(cfg: &ServerConfig, fingerprint: &str) -> anyhow::Result<()> {
    let mdns = mdns_sd::ServiceDaemon::new()?;
    let service_type = "_lanwechat._tcp.local.";
    let instance_name = &cfg.server_name;
    let host_name = format!("{}.local.", cfg.server_name.to_lowercase().replace(' ', "-"));
    // Advertise the full SHA-256 fingerprint so a client can auto-pin the
    // discovered server without asking the user to type anything.
    let fp_prefix = &fingerprint[..16.min(fingerprint.len())];
    let properties = [("ver", "1"), ("fp", fingerprint), ("fp16", fp_prefix), ("name", cfg.server_name.as_str())];
    let bind_ip = if cfg.bind_addr.ip().is_unspecified() {
        String::new()
    } else {
        cfg.bind_addr.ip().to_string()
    };
    let mut service_info = mdns_sd::ServiceInfo::new(
        service_type,
        instance_name,
        &host_name,
        bind_ip.as_str(),
        cfg.bind_addr.port(),
        &properties[..],
    )?;
    if bind_ip.is_empty() {
        service_info = service_info.enable_addr_auto();
    }
    mdns.register(service_info)?;
    std::mem::forget(mdns);
    info!("mDNS service advertised: {service_type}");
    Ok(())
}

fn spawn_janitor(state: std::sync::Arc<AppState>) {
    let interval_secs = state.cfg.cleanup_interval_secs.max(1);
    tokio::spawn(async move {
        let mut tick = tokio::time::interval(std::time::Duration::from_secs(interval_secs));
        tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Skip);
        loop {
            tick.tick().await;
            run_janitor_once(&state);
        }
    });
}

/// Deletes a blob's ciphertext directory and metadata row only when no
/// transfer is actively using it. Returns `Ok(false)` if deferred.
/// The blob must already be marked `deleting` so no new operation can start.
pub fn purge_blob_if_idle(
    state: &std::sync::Arc<AppState>,
    rec: &BlobRecord,
) -> std::io::Result<bool> {
    let active = state.blob_active.lock().unwrap();
    if active.get(&rec.blob_id).copied().unwrap_or(0) > 0 {
        return Ok(false);
    }
    if !rec.storage_path.is_empty() {
        match std::fs::remove_dir_all(&rec.storage_path) {
            Ok(()) => {}
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
            Err(e) => return Err(e),
        }
    }
    state
        .db
        .delete_blob(&rec.blob_id)
        .map_err(|e| std::io::Error::new(std::io::ErrorKind::Other, e.to_string()))?;
    Ok(true)
}

/// One idempotent cleanup pass. Expired ciphertext (and blobs explicitly
/// marked for deletion) is purged; rows whose transfer is still active are
/// deferred to the next pass. Only non-sensitive metadata is logged.
pub fn run_janitor_once(state: &std::sync::Arc<AppState>) {
    let now = crate::state::now_secs();
    match state.db.list_expired_blobs(now) {
        Ok(blobs) => {
            for b in blobs {
                if !b.deleting {
                    if state.db.mark_blob_deleting(&b.blob_id).is_err() {
                        warn!(upload_id = %b.blob_id, "blob cleanup mark-deleting failed; will retry");
                        continue;
                    }
                }
                let size = if b.ciphertext_size > 0 {
                    b.ciphertext_size
                } else {
                    b.total_size
                };
                match purge_blob_if_idle(state, &b) {
                    Ok(true) => info!(
                        upload_id = %b.blob_id,
                        size,
                        expired_at = b.expires_at,
                        "expired blob ciphertext purged"
                    ),
                    Ok(false) => info!(
                        upload_id = %b.blob_id,
                        size,
                        expired_at = b.expires_at,
                        "blob cleanup deferred while transfer active"
                    ),
                    Err(e) => warn!(
                        upload_id = %b.blob_id,
                        size,
                        expired_at = b.expires_at,
                        kind = ?e.kind(),
                        "blob cleanup failed; will retry"
                    ),
                }
            }
        }
        Err(e) => warn!(error = %e, "blob janitor query failed"),
    }
    // Offline envelopes expire after 30 days to bound server storage.
    if let Ok(n) = state.db.prune_offline_envelopes(30 * 24 * 3600) {
        if n > 0 {
            info!(count = n, "pruned stale offline envelopes");
        }
    }
    // Undelivered group notices (removed/dissolved groups) also expire.
    if let Ok(n) = state.db.prune_group_notices(30 * 24 * 3600) {
        if n > 0 {
            info!(count = n, "pruned stale group state notices");
        }
    }
    if let Ok(n) = state.db.prune_group_dissolves(30 * 24 * 3600) {
        if n > 0 {
            info!(count = n, "pruned stale group dissolve notices");
        }
    }
}

