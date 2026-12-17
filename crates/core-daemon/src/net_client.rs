use std::collections::HashMap;
use std::net::{IpAddr, Ipv4Addr, SocketAddr};
use std::sync::Arc;
use std::time::Duration;

use anyhow::Context;
use bytes::Bytes;
use crypto_e2ee::identity::IdentityKeyPair;
use futures_util::{SinkExt, StreamExt};
use http_body_util::{BodyExt, Full};
use hyper::body::Incoming;
use hyper::client::conn::http1::SendRequest;
use hyper::{Method, Request, StatusCode};
use hyper_util::rt::TokioIo;
use prost::Message as ProstMessage;
use rustls::client::danger::{HandshakeSignatureValid, ServerCertVerified, ServerCertVerifier};
use rustls::pki_types::{CertificateDer, ServerName, UnixTime};
use rustls::{ClientConfig, DigitallySignedStruct, Error as RustlsError, SignatureScheme};
use serde::Deserialize;
use sha2::{Digest, Sha256};
use shared_proto::relay::{
    server_envelope, AuthResponse, ServerEnvelope, TargetType,
};
use tokio::net::TcpStream;
use tokio::sync::{broadcast, mpsc, oneshot};
use tokio::task::JoinHandle;
use tokio_rustls::client::TlsStream;
use tokio_rustls::TlsConnector;
use tokio_tungstenite::tungstenite::Message as WsMessage;
use tracing::{debug, warn};

/// TOFU (Trust On First Use) TLS 1.3 Server Certificate Fingerprint Verifier.
#[derive(Debug)]
pub struct PinnedFingerprintVerifier {
    expected_sha256_hex: String,
}

impl PinnedFingerprintVerifier {
    pub fn new(expected_sha256_hex: String) -> Self {
        Self {
            expected_sha256_hex: expected_sha256_hex.to_lowercase(),
        }
    }
}

impl ServerCertVerifier for PinnedFingerprintVerifier {
    fn verify_server_cert(
        &self,
        end_entity: &CertificateDer<'_>,
        _intermediates: &[CertificateDer<'_>],
        _server_name: &ServerName<'_>,
        _ocsp_response: &[u8],
        _now: UnixTime,
    ) -> Result<ServerCertVerified, RustlsError> {
        let fp = hex::encode(Sha256::digest(end_entity.as_ref()));
        if fp == self.expected_sha256_hex {
            Ok(ServerCertVerified::assertion())
        } else {
            Err(RustlsError::General(format!(
                "TLS server fingerprint mismatch: expected {}, got {fp}",
                self.expected_sha256_hex
            )))
        }
    }

    fn verify_tls12_signature(
        &self,
        _message: &[u8],
        _cert: &CertificateDer<'_>,
        _dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, RustlsError> {
        Ok(HandshakeSignatureValid::assertion())
    }

    fn verify_tls13_signature(
        &self,
        _message: &[u8],
        _cert: &CertificateDer<'_>,
        _dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, RustlsError> {
        Ok(HandshakeSignatureValid::assertion())
    }

    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> {
        vec![
            SignatureScheme::ECDSA_NISTP256_SHA256,
            SignatureScheme::ECDSA_NISTP384_SHA384,
            SignatureScheme::ED25519,
            SignatureScheme::RSA_PSS_SHA256,
            SignatureScheme::RSA_PKCS1_SHA256,
        ]
    }
}

pub fn build_pinned_tls_config(expected_sha256_hex: String) -> Arc<ClientConfig> {
    let _ = rustls::crypto::ring::default_provider().install_default();
    let cfg = ClientConfig::builder()
        .dangerous()
        .with_custom_certificate_verifier(Arc::new(PinnedFingerprintVerifier::new(
            expected_sha256_hex,
        )))
        .with_no_client_auth();
    Arc::new(cfg)
}

/// Probe a relay's certificate to learn its SHA-256 fingerprint before pinning.
/// Used only for first-use discovery / a manually entered address.
#[derive(Debug)]
struct AcceptAnyCertVerifier;

impl ServerCertVerifier for AcceptAnyCertVerifier {
    fn verify_server_cert(
        &self,
        _end_entity: &CertificateDer<'_>,
        _intermediates: &[CertificateDer<'_>],
        _server_name: &ServerName<'_>,
        _ocsp_response: &[u8],
        _now: UnixTime,
    ) -> Result<ServerCertVerified, RustlsError> {
        Ok(ServerCertVerified::assertion())
    }

    fn verify_tls12_signature(
        &self,
        _message: &[u8],
        _cert: &CertificateDer<'_>,
        _dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, RustlsError> {
        Ok(HandshakeSignatureValid::assertion())
    }

    fn verify_tls13_signature(
        &self,
        _message: &[u8],
        _cert: &CertificateDer<'_>,
        _dss: &DigitallySignedStruct,
    ) -> Result<HandshakeSignatureValid, RustlsError> {
        Ok(HandshakeSignatureValid::assertion())
    }

    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> {
        vec![
            SignatureScheme::ECDSA_NISTP256_SHA256,
            SignatureScheme::ECDSA_NISTP384_SHA384,
            SignatureScheme::ED25519,
            SignatureScheme::RSA_PSS_SHA256,
            SignatureScheme::RSA_PKCS1_SHA256,
        ]
    }
}

pub async fn probe_server_fingerprint(addr: &str) -> anyhow::Result<String> {
    let _ = rustls::crypto::ring::default_provider().install_default();
    let cfg = ClientConfig::builder()
        .dangerous()
        .with_custom_certificate_verifier(Arc::new(AcceptAnyCertVerifier))
        .with_no_client_auth();
    let tls = tls_connect(addr, Arc::new(cfg)).await?;
    let (_, conn) = tls.get_ref();
    let cert = conn
        .peer_certificates()
        .and_then(|certs| certs.first())
        .ok_or_else(|| anyhow::anyhow!("服务器未提供证书"))?;
    Ok(hex::encode(Sha256::digest(cert.as_ref())))
}

pub async fn connect_tcp_ipv4(addr: &str) -> anyhow::Result<TcpStream> {
    let trimmed = addr.trim();
    if trimmed.contains('[') || trimmed.contains(']') || trimmed.matches(':').count() > 1 {
        anyhow::bail!("仅支持 IPv4 服务器地址，不支持 IPv6");
    }
    if let Ok(sock) = trimmed.parse::<SocketAddr>() {
        return match sock {
            SocketAddr::V4(v4) => {
                if v4.ip().is_unspecified() || v4.ip().is_multicast() || v4.ip().is_broadcast() {
                    anyhow::bail!("不支持的 IPv4 服务器地址");
                }
                Ok(TcpStream::connect(v4).await?)
            }
            SocketAddr::V6(_) => anyhow::bail!("仅支持 IPv4 服务器地址，不支持 IPv6"),
        };
    }
    let (host, port_str) = trimmed
        .rsplit_once(':')
        .ok_or_else(|| anyhow::anyhow!("服务器地址格式应为 IPv4:端口"))?;
    let host = host.trim();
    let port: u16 = port_str
        .trim()
        .parse()
        .map_err(|_| anyhow::anyhow!("端口号无效"))?;
    if host.is_empty() || port == 0 {
        anyhow::bail!("服务器地址或端口无效");
    }
    let addrs = tokio::net::lookup_host((host, port)).await?;
    let mut last_err = None;
    for sock in addrs {
        if let SocketAddr::V4(v4) = sock {
            if v4.ip().is_unspecified() || v4.ip().is_multicast() || v4.ip().is_broadcast() {
                continue;
            }
            match TcpStream::connect(v4).await {
                Ok(stream) => return Ok(stream),
                Err(e) => last_err = Some(e),
            }
        }
    }
    match last_err {
        Some(e) => Err(e.into()),
        None => anyhow::bail!("未能解析到可用的 IPv4 服务器地址"),
    }
}

async fn tls_connect(
    addr: &str,
    cfg: Arc<ClientConfig>,
) -> anyhow::Result<TlsStream<TcpStream>> {
    let tcp = connect_tcp_ipv4(addr).await?;
    let connector = TlsConnector::from(cfg);
    // The custom verifier pins the exact certificate; SNI value is irrelevant.
    let server_name = ServerName::try_from("localhost".to_string())?;
    Ok(connector.connect(server_name, tcp).await?)
}

/// One reusable HTTP/1.1-over-TLS connection (chunk uploads / downloads).
pub struct HttpsClient {
    sender: SendRequest<Full<Bytes>>,
    conn_task: JoinHandle<()>,
}

impl HttpsClient {
    pub async fn connect(addr: &str, cfg: Arc<ClientConfig>) -> anyhow::Result<Self> {
        let tls = tls_connect(addr, cfg).await?;
        let (sender, conn) = hyper::client::conn::http1::handshake(TokioIo::new(tls)).await?;
        let conn_task = tokio::spawn(async move {
            let _ = conn.await;
        });
        Ok(Self { sender, conn_task })
    }

    pub async fn request(
        &mut self,
        method: Method,
        path: &str,
        host: &str,
        extra_headers: &[(&str, String)],
        body: Vec<u8>,
    ) -> anyhow::Result<(StatusCode, Bytes)> {
        let mut builder = Request::builder()
            .method(method)
            .uri(path)
            .header("Host", host);
        for (k, v) in extra_headers {
            builder = builder.header(*k, v);
        }
        let req = builder.body(Full::new(Bytes::from(body)))?;
        let resp = self.sender.send_request(req).await?;
        let status = resp.status();
        let bytes = resp.into_body().collect().await?.to_bytes();
        Ok((status, bytes))
    }

    pub fn close(self) {
        self.conn_task.abort();
    }
}

pub struct DirectoryUser {
    pub user_id: String,
    pub display_name: String,
    pub avatar: String,
    pub group: String,
    pub ik_sign_pub_hex: String,
}

pub async fn fetch_directory(
    addr: &str,
    cfg: Arc<ClientConfig>,
    query: &str,
) -> anyhow::Result<Vec<DirectoryUser>> {
    let mut client = HttpsClient::connect(addr, cfg).await?;
    let path = if query.is_empty() {
        "/api/v1/directory".to_string()
    } else {
        format!(
            "/api/v1/directory?q={}",
            urlencode(query)
        )
    };
    let (status, body) = client
        .request(Method::GET, &path, addr, &[], Vec::new())
        .await?;
    client.close();
    if !status.is_success() {
        anyhow::bail!("directory request failed with {status}");
    }
    let list: Vec<serde_json::Value> = serde_json::from_slice(&body)?;
    Ok(list
        .into_iter()
        .filter_map(|v| {
            Some(DirectoryUser {
                user_id: v.get("user_id")?.as_str()?.to_string(),
                display_name: v
                    .get("display_name")
                    .and_then(|s| s.as_str())
                    .unwrap_or_default()
                    .to_string(),
                avatar: v
                    .get("avatar")
                    .and_then(|s| s.as_str())
                    .unwrap_or_default()
                    .to_string(),
                group: v
                    .get("group")
                    .and_then(|s| s.as_str())
                    .unwrap_or_default()
                    .to_string(),
                ik_sign_pub_hex: v
                    .get("ik_sign_pub_hex")
                    .and_then(|s| s.as_str())
                    .unwrap_or_default()
                    .to_string(),
            })
        })
        .collect())
}

fn urlencode(s: &str) -> String {
    let mut out = String::new();
    for b in s.as_bytes() {
        match b {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' => {
                out.push(*b as char)
            }
            _ => out.push_str(&format!("%{b:02X}")),
        }
    }
    out
}

pub async fn register_http(
    addr: &str,
    tls_cfg: Arc<ClientConfig>,
    user_id: &str,
    display_name: &str,
    avatar: &str,
    id: &IdentityKeyPair,
    spk: &crypto_e2ee::identity::SignedPreKey,
    opks: &[crypto_e2ee::identity::OneTimePreKey],
) -> anyhow::Result<()> {
    let mut client = HttpsClient::connect(addr, tls_cfg).await?;
    let body_json = serde_json::json!({
        "user_id": user_id,
        "display_name": display_name,
        "avatar": avatar,
        "ik_sign_pub_hex": hex::encode(id.sign_public),
        "ik_dh_pub_hex": hex::encode(id.dh_public),
        "identity_binding_sig_hex": hex::encode(&id.binding_signature),
        "spk_id": spk.spk_id,
        "spk_pub_hex": hex::encode(spk.public),
        "spk_sig_hex": hex::encode(&spk.signature),
        "opks": opks.iter().map(|o| serde_json::json!({
            "opk_id": o.opk_id,
            "opk_pub_hex": hex::encode(o.public),
        })).collect::<Vec<_>>(),
    });
    let (status, bytes) = client
        .request(
            Method::POST,
            "/api/v1/register",
            addr,
            &[("Content-Type", "application/json".to_string())],
            serde_json::to_vec(&body_json)?,
        )
        .await?;
    client.close();
    if !status.is_success() {
        anyhow::bail!(
            "register failed ({status}): {}",
            String::from_utf8_lossy(&bytes)
        );
    }
    Ok(())
}

pub async fn update_profile_http(
    addr: &str,
    tls_cfg: Arc<ClientConfig>,
    user_id: &str,
    display_name: &str,
    avatar: &str,
    group: &str,
    id: &IdentityKeyPair,
) -> anyhow::Result<()> {
    let ts = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0);
    let canonical =
        shared_proto::signing::update_profile_payload(user_id, ts, display_name, avatar, group);
    let sig_hex = hex::encode(id.sign(canonical.as_bytes()));
    let mut client = HttpsClient::connect(addr, tls_cfg).await?;
    let body_json = serde_json::json!({
        "user_id": user_id,
        "display_name": display_name,
        "avatar": avatar,
        "group": group,
        "timestamp_ms": ts,
        "signature_hex": sig_hex,
    });
    let (status, bytes) = client
        .request(
            Method::POST,
            "/api/v1/profile",
            addr,
            &[("Content-Type", "application/json".to_string())],
            serde_json::to_vec(&body_json)?,
        )
        .await?;
    client.close();
    if !status.is_success() {
        anyhow::bail!(
            "update profile failed ({status}): {}",
            String::from_utf8_lossy(&bytes)
        );
    }
    Ok(())
}

#[derive(Clone, Debug, Deserialize)]
pub struct RemoteBackupMeta {
    pub exists: bool,
    #[serde(default)]
    pub user_id: String,
    #[serde(default)]
    pub version: i64,
    #[serde(default)]
    pub size: i64,
    #[serde(default)]
    pub sha256: String,
    #[serde(default)]
    pub updated_at: i64,
    #[serde(default)]
    pub recovery_pub_hex: String,
    #[serde(default)]
    pub kdf: RemoteBackupKdf,
}

#[derive(Clone, Debug, Default, Deserialize)]
pub struct RemoteBackupKdf {
    #[serde(default)]
    pub algorithm: String,
    #[serde(default)]
    pub iterations: u32,
    #[serde(default)]
    pub salt_hex: String,
}

#[derive(Clone, Debug, Deserialize)]
pub struct BackupUploadResult {
    pub version: i64,
    pub size: i64,
    pub sha256: String,
    #[serde(default)]
    pub updated_at_ms: i64,
    #[serde(default)]
    pub duplicate: bool,
}

pub struct DownloadedBackup {
    pub bytes: Vec<u8>,
    pub version: Option<i64>,
}

fn backup_query_escape(s: &str) -> String {
    let mut out = String::new();
    for b in s.as_bytes() {
        if b.is_ascii_alphanumeric() || matches!(*b, b'-' | b'_' | b'.' | b'~') {
            out.push(*b as char);
        } else {
            out.push_str(&format!("%{:02X}", b));
        }
    }
    out
}

fn json_error(status: StatusCode, bytes: &[u8]) -> anyhow::Error {
    let body = String::from_utf8_lossy(bytes);
    let detail = body.trim();
    if detail.is_empty() {
        anyhow::anyhow!("HTTP {status}")
    } else {
        anyhow::anyhow!("HTTP {status}: {detail}")
    }
}

pub async fn fetch_backup_meta(
    addr: &str,
    tls_cfg: Arc<ClientConfig>,
    user_id: &str,
) -> anyhow::Result<RemoteBackupMeta> {
    let mut client = HttpsClient::connect(addr, tls_cfg).await?;
    let path = format!("/api/v1/backup/meta?user_id={}", backup_query_escape(user_id));
    let (status, bytes) = client
        .request(Method::GET, &path, addr, &[], Vec::new())
        .await?;
    client.close();
    if !status.is_success() {
        return Err(json_error(status, &bytes));
    }
    let meta: RemoteBackupMeta =
        serde_json::from_slice(&bytes).context("invalid backup metadata response")?;
    Ok(meta)
}

#[allow(clippy::too_many_arguments)]
pub async fn upload_migration_backup(
    addr: &str,
    tls_cfg: Arc<ClientConfig>,
    user_id: &str,
    identity: &IdentityKeyPair,
    package: &[u8],
    recovery_pub_hex: &str,
    salt_hex: &str,
    kdf_iterations: u32,
    kdf_algorithm: &str,
    overwrite: bool,
) -> anyhow::Result<BackupUploadResult> {
    if package.is_empty() {
        anyhow::bail!("备份包为空");
    }
    let digest_hex = hex::encode(Sha256::digest(package));
    let ts = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0);
    let canonical = shared_proto::signing::backup_put_payload(
        user_id,
        ts,
        &digest_hex,
        overwrite,
        recovery_pub_hex,
    );
    let sig_hex = hex::encode(identity.sign(canonical.as_bytes()));
    let headers = vec![
        ("Content-Type", "application/octet-stream".to_string()),
        ("X-User-Id", user_id.to_string()),
        ("X-Timestamp", ts.to_string()),
        ("X-Signature", sig_hex),
        ("X-Backup-Recovery-Pub", recovery_pub_hex.to_string()),
        ("X-Backup-Kdf-Algo", kdf_algorithm.to_string()),
        ("X-Backup-Kdf-Iterations", kdf_iterations.to_string()),
        ("X-Backup-Salt", salt_hex.to_string()),
        ("X-Backup-Overwrite", if overwrite { "1" } else { "0" }.to_string()),
    ];
    let mut client = HttpsClient::connect(addr, tls_cfg).await?;
    let (status, bytes) = client
        .request(Method::PUT, "/api/v1/backup", addr, &headers, package.to_vec())
        .await?;
    client.close();
    if !status.is_success() {
        return Err(json_error(status, &bytes));
    }
    let parsed: BackupUploadResult =
        serde_json::from_slice(&bytes).context("invalid backup upload response")?;
    Ok(parsed)
}

pub async fn download_migration_backup_identity(
    addr: &str,
    tls_cfg: Arc<ClientConfig>,
    user_id: &str,
    identity: &IdentityKeyPair,
    version: Option<i64>,
) -> anyhow::Result<DownloadedBackup> {
    let ts = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0);
    let canonical = shared_proto::signing::backup_get_payload(user_id, ts);
    let sig_hex = hex::encode(identity.sign(canonical.as_bytes()));
    let path = match version {
        Some(v) => format!("/api/v1/backup?version={v}"),
        None => "/api/v1/backup".to_string(),
    };
    let headers = vec![
        ("X-User-Id", user_id.to_string()),
        ("X-Timestamp", ts.to_string()),
        ("X-Signature", sig_hex),
        ("X-Backup-Auth", "identity".to_string()),
    ];
    let mut client = HttpsClient::connect(addr, tls_cfg).await?;
    let (status, bytes) = client
        .request(Method::GET, &path, addr, &headers, Vec::new())
        .await?;
    client.close();
    if !status.is_success() {
        return Err(json_error(status, &bytes));
    }
    Ok(DownloadedBackup {
        bytes: bytes.to_vec(),
        version: None,
    })
}

pub async fn download_migration_backup_recovery(
    addr: &str,
    tls_cfg: Arc<ClientConfig>,
    user_id: &str,
    recovery_key: &crypto_e2ee::backup::RecoveryKey,
    version: Option<i64>,
) -> anyhow::Result<DownloadedBackup> {
    let ts = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0);
    let canonical = shared_proto::signing::backup_recover_payload(user_id, ts);
    let sig_hex = hex::encode(recovery_key.sign(canonical.as_bytes()));
    let path = match version {
        Some(v) => format!("/api/v1/backup?version={v}"),
        None => "/api/v1/backup".to_string(),
    };
    let headers = vec![
        ("X-User-Id", user_id.to_string()),
        ("X-Timestamp", ts.to_string()),
        ("X-Signature", sig_hex),
        ("X-Backup-Auth", "recovery".to_string()),
    ];
    let mut client = HttpsClient::connect(addr, tls_cfg).await?;
    let (status, bytes) = client
        .request(Method::GET, &path, addr, &headers, Vec::new())
        .await?;
    client.close();
    if !status.is_success() {
        return Err(json_error(status, &bytes));
    }
    Ok(DownloadedBackup {
        bytes: bytes.to_vec(),
        version: None,
    })
}

#[derive(Clone, Debug)]
pub struct DiscoveredServer {
    pub name: String,
    pub host: String,
    pub port: u16,
    pub fp_prefix: String,
    pub fp_full: String,
}

/// Formats an IPv4 host and port as `host:port`.
pub fn format_host_port(host: &str, port: u16) -> String {
    let h = host
        .trim()
        .trim_start_matches('[')
        .trim_end_matches(']');
    format!("{h}:{port}")
}

fn addr_rank(ip: IpAddr) -> u8 {
    match ip {
        IpAddr::V4(v4) => {
            let o = v4.octets();
            if o[0] == 192 && o[1] == 168 {
                // Host-only adapters (VMware/VirtualBox) commonly use x.x.x.1;
                // prefer other LAN addresses first.
                if o[3] == 1 { 3 } else { 0 }
            } else if o[0] == 10 {
                1
            } else if o[0] == 172 && (16..=31).contains(&o[1]) {
                2
            } else if v4.is_loopback() {
                5
            } else {
                4
            }
        }
        IpAddr::V6(_) => u8::MAX,
    }
}

fn usable_lan_addr(ip: IpAddr) -> bool {
    match ip {
        IpAddr::V4(v4) => {
            !v4.is_unspecified()
                && !v4.is_multicast()
                && !v4.is_broadcast()
                && !(v4.octets()[0] == 169 && v4.octets()[1] == 254)
        }
        IpAddr::V6(_) => false,
    }
}

pub async fn discover_lan_servers(timeout: Duration) -> anyhow::Result<Vec<DiscoveredServer>> {
    let mdns = mdns_sd::ServiceDaemon::new()?;
    let rx = mdns.browse("_lanwechat._tcp.local.")?;
    let mut found = Vec::new();
    let deadline = tokio::time::Instant::now() + timeout;

    while tokio::time::Instant::now() < deadline {
        match tokio::time::timeout(Duration::from_millis(150), async { rx.try_recv() }).await {
            Ok(Ok(mdns_sd::ServiceEvent::ServiceResolved(info))) => {
                let mut addrs: Vec<IpAddr> = info
                    .get_addresses()
                    .iter()
                    .copied()
                    .filter(|ip| ip.is_ipv4() && usable_lan_addr(*ip))
                    .collect();
                addrs.sort_by_key(|ip| addr_rank(*ip));
                if let Some(ip) = addrs.into_iter().next() {
                    let fp_full = info
                        .get_properties()
                        .get_property_val_str("fp")
                        .unwrap_or("")
                        .to_string();
                    let fp_prefix = if fp_full.len() >= 64 {
                        fp_full[..16].to_string()
                    } else {
                        info.get_properties()
                            .get_property_val_str("fp16")
                            .unwrap_or("")
                            .to_string()
                    };
                    let display = info
                        .get_properties()
                        .get_property_val_str("name")
                        .unwrap_or(info.get_fullname())
                        .to_string();
                    let host = ip.to_string();
                    if !found.iter().any(|s: &DiscoveredServer| {
                        s.host == host && s.port == info.get_port()
                    }) {
                        found.push(DiscoveredServer {
                            name: display,
                            host,
                            port: info.get_port(),
                            fp_prefix,
                            fp_full,
                        });
                    }
                }
            }
            _ => tokio::time::sleep(Duration::from_millis(50)).await,
        }
    }
    let _ = mdns.shutdown();
    // Prefer a real LAN IPv4 address: 192.168.x.x (non-.1 host addresses first),
    // then 10.x.x.x, then 172.16-31.x.x, then other IPv4.
    found.sort_by(|a, b| {
        let ka = addr_rank(a.host.parse::<IpAddr>().unwrap_or(IpAddr::V4(Ipv4Addr::UNSPECIFIED)));
        let kb = addr_rank(b.host.parse::<IpAddr>().unwrap_or(IpAddr::V4(Ipv4Addr::UNSPECIFIED)));
        ka.cmp(&kb).then_with(|| a.host.cmp(&b.host))
    });
    Ok(found)
}

#[derive(Clone, Debug)]
pub enum NetEvent {
    Connected,
    Disconnected(String),
    AuthFailed(String),
    Kicked(String),
    Delivered(shared_proto::relay::DeliverCipherMessage),
    GroupStatePushed(shared_proto::relay::GroupStateSync),
    GroupDissolvedPushed(shared_proto::relay::GroupDissolved),
    ProfileUpdated(shared_proto::relay::ProfileUpdated),
    Toast(String),
}

pub enum NetCmd {
    Request {
        envelope: ServerEnvelope,
        reply: oneshot::Sender<Result<ServerEnvelope, String>>,
    },
    Fire(ServerEnvelope),
    Shutdown,
}

#[derive(Clone)]
pub struct NetHandle {
    tx: mpsc::Sender<NetCmd>,
}

impl NetHandle {
    pub async fn request(
        &self,
        envelope: ServerEnvelope,
        timeout: Duration,
    ) -> anyhow::Result<ServerEnvelope> {
        let (tx, rx) = oneshot::channel();
        self.tx
            .send(NetCmd::Request {
                envelope,
                reply: tx,
            })
            .await
            .map_err(|_| anyhow::anyhow!("network task stopped"))?;
        match tokio::time::timeout(timeout, rx).await {
            Ok(Ok(Ok(env))) => Ok(env),
            Ok(Ok(Err(e))) => Err(anyhow::anyhow!(e)),
            Ok(Err(_)) => Err(anyhow::anyhow!("network request cancelled")),
            Err(_) => Err(anyhow::anyhow!("network request timed out")),
        }
    }

    pub async fn fire(&self, envelope: ServerEnvelope) -> anyhow::Result<()> {
        self.tx
            .send(NetCmd::Fire(envelope))
            .await
            .map_err(|_| anyhow::anyhow!("network task stopped"))
    }

    pub async fn shutdown(&self) {
        let _ = self.tx.send(NetCmd::Shutdown).await;
    }
}

pub struct NetSession {
    pub handle: NetHandle,
    pub events: broadcast::Receiver<NetEvent>,
}

/// Spawns the WS client supervisor. Reconnects with exponential backoff.
pub fn spawn_net(
    addr: String,
    fingerprint: String,
    user_id: String,
    identity: IdentityKeyPair,
) -> NetSession {
    let (cmd_tx, cmd_rx) = mpsc::channel::<NetCmd>(512);
    let (ev_tx, ev_rx) = broadcast::channel::<NetEvent>(1024);
    tokio::spawn(supervisor(addr, fingerprint, user_id, identity, cmd_rx, ev_tx));
    NetSession {
        handle: NetHandle { tx: cmd_tx },
        events: ev_rx,
    }
}

async fn supervisor(
    addr: String,
    fingerprint: String,
    user_id: String,
    identity: IdentityKeyPair,
    mut cmd_rx: mpsc::Receiver<NetCmd>,
    events: broadcast::Sender<NetEvent>,
) {
    let tls_cfg = build_pinned_tls_config(fingerprint);
    let mut backoff = 2u64;
    let mut first = true;

    loop {
        if first {
            first = false;
        } else {
            let _ = events.send(NetEvent::Disconnected("连接已断开，正在重连…".into()));
            tokio::time::sleep(Duration::from_secs(backoff)).await;
            backoff = (backoff * 2).min(30);
        }

        // Drain a pending shutdown before connecting.
        match cmd_rx.try_recv() {
            Ok(NetCmd::Shutdown) | Err(mpsc::error::TryRecvError::Disconnected) => return,
            _ => {}
        }

        let connected = async {
            let tcp = connect_tcp_ipv4(&addr).await?;
            let connector = TlsConnector::from(tls_cfg.clone());
            let server_name = ServerName::try_from("localhost".to_string())?;
            let tls = connector.connect(server_name, tcp).await?;
            let url = format!("wss://{addr}/ws/v1");
            let (ws, _) = tokio_tungstenite::client_async(url, tls).await?;
            login_ws(ws, &user_id, &identity).await
        }
        .await;

        match connected {
            Ok(ws) => {
                backoff = 2;
                let _ = events.send(NetEvent::Connected);
                match serve(ws, &mut cmd_rx, &events).await {
                    ServeExit::Shutdown => return,
                    ServeExit::Closed(reason) => {
                        debug!(reason = %reason, "websocket closed");
                    }
                }
            }
            Err(e) => {
                let msg = e.to_string();
                let _ = events.send(NetEvent::AuthFailed(msg.clone()));
                // Permanent failures (unknown user, fingerprint mismatch) should not spin.
                if msg.contains("fingerprint") || msg.contains("login rejected") {
                    let _ = events.send(NetEvent::Disconnected(msg));
                    return;
                }
            }
        }
    }
}

type WsStream =
    tokio_tungstenite::WebSocketStream<tokio_rustls::client::TlsStream<TcpStream>>;

async fn login_ws(
    mut ws: WsStream,
    user_id: &str,
    identity: &IdentityKeyPair,
) -> anyhow::Result<WsStream> {
    let challenge_bytes = match ws.next().await {
        Some(Ok(WsMessage::Binary(b))) => b,
        other => anyhow::bail!("expected AuthChallenge, got {other:?}"),
    };
    let env = ServerEnvelope::decode(challenge_bytes.as_ref())?;
    let nonce = match env.payload {
        Some(server_envelope::Payload::AuthChallenge(c)) => c.nonce,
        _ => anyhow::bail!("unexpected first server envelope"),
    };
    let sig = identity.sign(&nonce);
    let auth_resp = ServerEnvelope {
        seq_id: 1,
        payload: Some(server_envelope::Payload::AuthResponse(AuthResponse {
            user_id: user_id.to_string(),
            device_id: 1,
            signature: sig,
        })),
    };
    ws.send(WsMessage::Binary(auth_resp.encode_to_vec().into()))
        .await?;

    let res_bytes = match ws.next().await {
        Some(Ok(WsMessage::Binary(b))) => b,
        other => anyhow::bail!("expected AuthResult, got {other:?}"),
    };
    let res_env = ServerEnvelope::decode(res_bytes.as_ref())?;
    match res_env.payload {
        Some(server_envelope::Payload::AuthResult(r)) if r.ok => Ok(ws),
        Some(server_envelope::Payload::AuthResult(r)) => {
            anyhow::bail!("login rejected: {}", r.error_message)
        }
        _ => anyhow::bail!("unexpected auth result"),
    }
}

enum ServeExit {
    Shutdown,
    Closed(String),
}

async fn serve(
    mut ws: WsStream,
    cmd_rx: &mut mpsc::Receiver<NetCmd>,
    events: &broadcast::Sender<NetEvent>,
) -> ServeExit {
    let mut pending: HashMap<u64, oneshot::Sender<Result<ServerEnvelope, String>>> = HashMap::new();
    let mut next_seq = 100u64;

    loop {
        tokio::select! {
            cmd = cmd_rx.recv() => {
                match cmd {
                    None => return ServeExit::Shutdown,
                    Some(NetCmd::Shutdown) => {
                        let _ = ws.close(None).await;
                        return ServeExit::Shutdown;
                    }
                    Some(NetCmd::Fire(mut env)) => {
                        if env.seq_id == 0 {
                            next_seq += 1;
                            env.seq_id = next_seq;
                        }
                        if ws.send(WsMessage::Binary(env.encode_to_vec().into())).await.is_err() {
                            return ServeExit::Closed("send failed".into());
                        }
                    }
                    Some(NetCmd::Request { mut envelope, reply }) => {
                        next_seq += 1;
                        envelope.seq_id = next_seq;
                        pending.insert(next_seq, reply);
                        if ws.send(WsMessage::Binary(envelope.encode_to_vec().into())).await.is_err() {
                            if let Some(tx) = pending.remove(&next_seq) {
                                let _ = tx.send(Err("connection lost".into()));
                            }
                            return ServeExit::Closed("send failed".into());
                        }
                    }
                }
            }
            incoming = ws.next() => {
                match incoming {
                    Some(Ok(WsMessage::Binary(bytes))) => {
                        let Ok(env) = ServerEnvelope::decode(bytes.as_ref()) else {
                            continue;
                        };
                        if env.seq_id != 0 {
                            if let Some(tx) = pending.remove(&env.seq_id) {
                                let _ = tx.send(Ok(env));
                                continue;
                            }
                        }
                        match env.payload {
                            Some(server_envelope::Payload::DeliverCipherMessage(d)) => {
                                let _ = events.send(NetEvent::Delivered(d));
                            }
                            Some(server_envelope::Payload::GroupStateSync(g)) => {
                                let _ = events.send(NetEvent::GroupStatePushed(g));
                            }
                            Some(server_envelope::Payload::GroupDissolved(d)) => {
                                let _ = events.send(NetEvent::GroupDissolvedPushed(d));
                            }
                            Some(server_envelope::Payload::ProfileUpdated(profile)) => {
                                let _ = events.send(NetEvent::ProfileUpdated(profile));
                            }
                            Some(server_envelope::Payload::AuthResult(r)) if !r.ok => {
                                let reason = if r.error_message.contains("其他设备") {
                                    r.error_message.clone()
                                } else {
                                    format!("登录失败：{}", r.error_message)
                                };
                                let _ = events.send(NetEvent::Kicked(reason.clone()));
                                return ServeExit::Closed(reason);
                            }
                            _ => {}
                        }
                    }
                    Some(Ok(WsMessage::Close(frame))) => {
                        return ServeExit::Closed(format!("closed: {frame:?}"));
                    }
                    Some(Ok(_)) => {}
                    Some(Err(e)) => {
                        warn!(error = %e, "websocket error");
                        for (_, tx) in pending.drain() {
                            let _ = tx.send(Err("connection lost".into()));
                        }
                        return ServeExit::Closed(e.to_string());
                    }
                    None => {
                        for (_, tx) in pending.drain() {
                            let _ = tx.send(Err("connection closed".into()));
                        }
                        return ServeExit::Closed("stream ended".into());
                    }
                }
            }
        }
    }
}

pub fn direct_target(peer_id: &str) -> (TargetType, String) {
    (TargetType::Direct, peer_id.to_string())
}
