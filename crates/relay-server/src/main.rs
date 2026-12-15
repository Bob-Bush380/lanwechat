use relay_server::config::ServerConfig;
use relay_server::start_relay_server;

const USAGE: &str = r#"LanWeChat blind relay server

Usage:
  wechat-server [OPTIONS]

Options:
  --config <path>              TOML configuration file
  --bind <ipv4:port>           IPv4 listen address (default 0.0.0.0:8443)
  --data-dir <path>            Data directory (default ./relay-data)
  --directory-mode <mode>      strict | lan_visible (default lan_visible)
  --name <name>                Server display name (mDNS/TXT)
  --no-mdns                    Disable mDNS advertisement
  --max-blob-size <bytes>      Maximum encrypted blob size (default 2 GiB)
  --blob-ttl-hours <hours>     Blob retention window (default 168)
  --max-offline-per-user <n>   Offline ciphertext queue cap per user
  --init-self-signed-cert      Generate (or reuse) the TLS certificate and print fingerprint
  --print-fingerprint          Print the server certificate SHA-256 fingerprint and exit
  --generate-config [path]     Write a TOML config template and exit
  -h, --help                   Show this help
"#;

#[tokio::main]
async fn main() -> anyhow::Result<()> {
    tracing_subscriber::fmt()
        .with_env_filter(
            tracing_subscriber::EnvFilter::try_from_default_env()
                .unwrap_or_else(|_| tracing_subscriber::EnvFilter::new("info")),
        )
        .init();

    let raw_args: Vec<String> = std::env::args().skip(1).collect();
    if raw_args.iter().any(|a| a == "--help" || a == "-h") {
        print!("{USAGE}");
        return Ok(());
    }

    let cfg = ServerConfig::from_args()?;

    if let Some(pos) = raw_args.iter().position(|a| a == "--generate-config") {
        let path = raw_args
            .get(pos + 1)
            .filter(|v| !v.starts_with("--"))
            .cloned()
            .unwrap_or_else(|| "server.toml".to_string());
        std::fs::create_dir_all(&cfg.data_dir)?;
        std::fs::write(&path, cfg.to_toml_string())?;
        println!("wrote config template to {path}");
        return Ok(());
    }

    if raw_args.iter().any(|a| a == "--init-self-signed-cert") {
        let loaded = relay_server::tls::load_or_generate_tls(&cfg.data_dir)?;
        println!("certificate: {}", cfg.data_dir.join("server-cert.pem").display());
        println!("fingerprint: {}", loaded.cert_fingerprint_hex);
        return Ok(());
    }

    if raw_args.iter().any(|a| a == "--print-fingerprint") {
        let loaded = relay_server::tls::load_or_generate_tls(&cfg.data_dir)?;
        println!("{}", loaded.cert_fingerprint_hex);
        return Ok(());
    }

    let running = start_relay_server(cfg).await?;
    running.handle.await?;
    Ok(())
}
