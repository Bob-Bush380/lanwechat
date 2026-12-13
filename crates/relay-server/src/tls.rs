use std::fs;
use std::io::BufReader;
use std::path::Path;
use std::sync::Arc;

use rustls::pki_types::{CertificateDer, PrivateKeyDer};
use rustls::ServerConfig as RustlsServerConfig;
use sha2::{Digest, Sha256};
use tracing::info;

pub struct LoadedTls {
    pub server_config: Arc<RustlsServerConfig>,
    pub cert_fingerprint_hex: String,
}

pub fn load_or_generate_tls(data_dir: &Path) -> anyhow::Result<LoadedTls> {
    let cert_path = data_dir.join("server-cert.pem");
    let key_path = data_dir.join("server-key.pem");

    if !cert_path.exists() || !key_path.exists() {
        fs::create_dir_all(data_dir)?;
        let subject_alt_names = vec![
            "localhost".to_string(),
            "127.0.0.1".to_string(),
            "lanwechat.local".to_string(),
        ];
        let cert = rcgen::generate_simple_self_signed(subject_alt_names)?;
        fs::write(&cert_path, cert.cert.pem())?;
        fs::write(&key_path, cert.key_pair.serialize_pem())?;
        info!(path = %cert_path.display(), "generated self-signed TLS 1.3 certificate");
    }

    let cert_file = fs::File::open(&cert_path)?;
    let mut cert_reader = BufReader::new(cert_file);
    let certs: Vec<CertificateDer<'static>> =
        rustls_pemfile::certs(&mut cert_reader).collect::<Result<_, _>>()?;
    if certs.is_empty() {
        anyhow::bail!("no certificates found in {}", cert_path.display());
    }

    let key_file = fs::File::open(&key_path)?;
    let mut key_reader = BufReader::new(key_file);
    let key: PrivateKeyDer<'static> = rustls_pemfile::private_key(&mut key_reader)?
        .ok_or_else(|| anyhow::anyhow!("no private key found in {}", key_path.display()))?;

    let fp = Sha256::digest(certs[0].as_ref());
    let cert_fingerprint_hex = hex::encode(fp);

    let _ = rustls::crypto::ring::default_provider().install_default();
    let mut tls_cfg = RustlsServerConfig::builder()
        .with_no_client_auth()
        .with_single_cert(certs, key)?;
    tls_cfg.alpn_protocols = vec![b"h2".to_vec(), b"http/1.1".to_vec()];

    Ok(LoadedTls {
        server_config: Arc::new(tls_cfg),
        cert_fingerprint_hex,
    })
}
