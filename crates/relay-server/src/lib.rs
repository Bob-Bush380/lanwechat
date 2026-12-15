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
use crate::db::RelayDb;
use crate::state::AppState;

pub struct RunningRelayServer {
    pub local_addr: SocketAddr,
    pub cert_fingerprint: String,
    pub handle: JoinHandle<()>,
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
        .with_state(app_state);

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
    tokio::spawn(async move {
        let mut tick = tokio::time::interval(std::time::Duration::from_secs(600));
        loop {
            tick.tick().await;
            run_janitor_once(&state);
        }
    });
}

pub fn run_janitor_once(state: &AppState) {
    use std::time::{SystemTime, UNIX_EPOCH};
    let now = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0);
    match state.db.list_expired_blobs(now) {
        Ok(blobs) => {
            for b in blobs {
                let _ = std::fs::remove_dir_all(&b.storage_path);
                let _ = state.db.delete_blob(&b.blob_id);
                info!(blob_id = %b.blob_id, "expired blob purged");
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

