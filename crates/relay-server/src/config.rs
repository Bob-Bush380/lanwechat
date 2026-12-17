use std::net::SocketAddr;
use std::path::PathBuf;

use serde::Deserialize;

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum DirectoryMode {
    Strict,
    LanVisible,
}

impl DirectoryMode {
    pub fn as_str(&self) -> &'static str {
        match self {
            DirectoryMode::Strict => "strict",
            DirectoryMode::LanVisible => "lan_visible",
        }
    }

    pub fn parse(value: &str) -> anyhow::Result<Self> {
        match value {
            "strict" => Ok(DirectoryMode::Strict),
            "lan_visible" => Ok(DirectoryMode::LanVisible),
            other => anyhow::bail!("invalid directory-mode: {other} (expected strict|lan_visible)"),
        }
    }
}

#[derive(Clone, Debug)]
pub struct ServerConfig {
    pub bind_addr: SocketAddr,
    pub data_dir: PathBuf,
    pub directory_mode: DirectoryMode,
    pub enable_mdns: bool,
    pub server_name: String,
    pub max_blob_size: u64,
    pub blob_ttl_hours: u64,
    /// How often the relay runs its expired-blob cleanup pass.
    pub cleanup_interval_secs: u64,
    /// Global cap for stored encrypted blob bytes (ciphertext incl. chunk tags).
    pub max_storage_bytes: u64,
    /// Per-account cap for stored encrypted blob bytes.
    pub max_storage_per_user_bytes: u64,
    pub max_offline_per_user: u64,
    /// Maximum accepted size of one encrypted migration backup package.
    pub max_backup_size: u64,
}

impl Default for ServerConfig {
    fn default() -> Self {
        Self {
            bind_addr: "0.0.0.0:8443".parse().unwrap(),
            data_dir: PathBuf::from("./relay-data"),
            directory_mode: DirectoryMode::LanVisible,
            enable_mdns: true,
            server_name: "LanWeChat-Relay".to_string(),
            max_blob_size: 16 * 1024 * 1024 * 1024, // 16 GiB
            blob_ttl_hours: 168,                   // 7 days
            cleanup_interval_secs: 600,
            max_storage_bytes: 20 * 1024 * 1024 * 1024, // 20 GiB
            max_storage_per_user_bytes: 4 * 1024 * 1024 * 1024, // 4 GiB
            max_offline_per_user: 10_000,
            max_backup_size: 32 * 1024 * 1024, // 32 MiB encrypted package cap
        }
    }
}

/// TOML file layout (all keys optional):
/// ```toml
/// bind = "0.0.0.0:8443"
/// data_dir = "./relay-data"
/// server_name = "LanWeChat-Relay"
/// directory_mode = "lan_visible"   # strict | lan_visible
/// enable_mdns = true
/// max_blob_size = 17179869184
/// blob_ttl_hours = 168
/// cleanup_interval_secs = 600
/// max_storage_bytes = 21474836480
/// max_storage_per_user_bytes = 4294967296
/// max_offline_per_user = 10000
/// ```
#[derive(Debug, Default, Deserialize)]
struct FileConfig {
    bind: Option<String>,
    data_dir: Option<String>,
    server_name: Option<String>,
    directory_mode: Option<String>,
    enable_mdns: Option<bool>,
    max_blob_size: Option<u64>,
    blob_ttl_hours: Option<u64>,
    blob_ttl_days: Option<u64>,
    cleanup_interval_secs: Option<u64>,
    max_storage_bytes: Option<u64>,
    max_storage_per_user_bytes: Option<u64>,
    max_offline_per_user: Option<u64>,
    max_backup_size: Option<u64>,
}

impl ServerConfig {
    /// Parses `--config <path>` first, then applies explicit CLI overrides.
    pub fn from_args() -> anyhow::Result<Self> {
        Self::from_args_iter(std::env::args().skip(1))
    }

    pub fn from_args_iter<I: IntoIterator<Item = String>>(args: I) -> anyhow::Result<Self> {
        let args: Vec<String> = args.into_iter().collect();
        let mut cfg = Self::default();

        // First pass: locate --config so that CLI flags always win.
        if let Some(pos) = args.iter().position(|a| a == "--config") {
            if let Some(path) = args.get(pos + 1) {
                let text = std::fs::read_to_string(path)
                    .map_err(|e| anyhow::anyhow!("failed to read config {path}: {e}"))?;
                let file: FileConfig = toml::from_str(&text)
                    .map_err(|e| anyhow::anyhow!("invalid TOML config {path}: {e}"))?;
                cfg.apply_file(file)?;
            }
        }

        let mut i = 0;
        while i < args.len() {
            let arg = args[i].as_str();
            let mut next = || -> Option<&String> {
                i += 1;
                args.get(i)
            };
            match arg {
                "--config" => {
                    let _ = next();
                }
                "--bind" => {
                    if let Some(v) = next() {
                        cfg.bind_addr = parse_ipv4_bind_addr(v)?;
                    }
                }
                "--data-dir" => {
                    if let Some(v) = next() {
                        cfg.data_dir = PathBuf::from(v);
                    }
                }
                "--directory-mode" => {
                    if let Some(v) = next() {
                        cfg.directory_mode = DirectoryMode::parse(v)?;
                    }
                }
                "--no-mdns" => cfg.enable_mdns = false,
                "--enable-mdns" => cfg.enable_mdns = true,
                "--name" => {
                    if let Some(v) = next() {
                        cfg.server_name = v.clone();
                    }
                }
                "--max-blob-size" => {
                    if let Some(v) = next() {
                        cfg.max_blob_size = v.parse()?;
                    }
                }
                "--blob-ttl-hours" => {
                    if let Some(v) = next() {
                        cfg.blob_ttl_hours = v.parse()?;
                    }
                }
                "--blob-ttl-days" => {
                    if let Some(v) = next() {
                        let days: u64 = v.parse()?;
                        cfg.blob_ttl_hours = days.saturating_mul(24);
                    }
                }
                "--cleanup-interval-secs" => {
                    if let Some(v) = next() {
                        cfg.cleanup_interval_secs = v.parse::<u64>()?.max(1);
                    }
                }
                "--max-storage-bytes" => {
                    if let Some(v) = next() {
                        cfg.max_storage_bytes = v.parse()?;
                    }
                }
                "--max-storage-per-user-bytes" => {
                    if let Some(v) = next() {
                        cfg.max_storage_per_user_bytes = v.parse()?;
                    }
                }
                "--max-offline-per-user" => {
                    if let Some(v) = next() {
                        cfg.max_offline_per_user = v.parse()?;
                    }
                }
                "--max-backup-size" => {
                    if let Some(v) = next() {
                        cfg.max_backup_size = v.parse()?;
                    }
                }
                "--print-fingerprint" | "--init-self-signed-cert" | "--help" | "-h" => {
                    // Handled by main before starting the server.
                }
                other => {
                    tracing::warn!(arg = other, "ignoring unknown CLI argument");
                }
            }
            i += 1;
        }
        Ok(cfg)
    }

    fn apply_file(&mut self, file: FileConfig) -> anyhow::Result<()> {
        if let Some(v) = file.bind {
            self.bind_addr = parse_ipv4_bind_addr(&v)?;
        }
        if let Some(v) = file.data_dir {
            self.data_dir = PathBuf::from(v);
        }
        if let Some(v) = file.server_name {
            self.server_name = v;
        }
        if let Some(v) = file.directory_mode {
            self.directory_mode = DirectoryMode::parse(&v)?;
        }
        if let Some(v) = file.enable_mdns {
            self.enable_mdns = v;
        }
        if let Some(v) = file.max_blob_size {
            self.max_blob_size = v;
        }
        if let Some(v) = file.blob_ttl_hours {
            self.blob_ttl_hours = v;
        }
        if let Some(v) = file.blob_ttl_days {
            self.blob_ttl_hours = v.saturating_mul(24);
        }
        if let Some(v) = file.cleanup_interval_secs {
            self.cleanup_interval_secs = v.max(1);
        }
        if let Some(v) = file.max_storage_bytes {
            self.max_storage_bytes = v;
        }
        if let Some(v) = file.max_storage_per_user_bytes {
            self.max_storage_per_user_bytes = v;
        }
        if let Some(v) = file.max_offline_per_user {
            self.max_offline_per_user = v;
        }
        if let Some(v) = file.max_backup_size {
            self.max_backup_size = v;
        }
        Ok(())
    }

    pub fn to_toml_string(&self) -> String {
        format!(
            "# LanWeChat blind relay configuration\nbind = \"{}\"\ndata_dir = \"{}\"\nserver_name = \"{}\"\ndirectory_mode = \"{}\"\nenable_mdns = {}\nmax_blob_size = {}\nblob_ttl_hours = {}\ncleanup_interval_secs = {}\nmax_storage_bytes = {}\nmax_storage_per_user_bytes = {}\nmax_offline_per_user = {}\nmax_backup_size = {}\n",
            self.bind_addr,
            self.data_dir.to_string_lossy().replace('\\', "/"),
            self.server_name,
            self.directory_mode.as_str(),
            self.enable_mdns,
            self.max_blob_size,
            self.blob_ttl_hours,
            self.cleanup_interval_secs,
            self.max_storage_bytes,
            self.max_storage_per_user_bytes,
            self.max_offline_per_user,
            self.max_backup_size
        )
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn cli_overrides_toml() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("server.toml");
        std::fs::write(
            &path,
            "bind = \"127.0.0.1:9000\"\nserver_name = \"FromFile\"\nenable_mdns = false\nblob_ttl_hours = 24\n",
        )
        .unwrap();
        let args = vec![
            "--config".to_string(),
            path.to_string_lossy().into_owned(),
            "--bind".to_string(),
            "127.0.0.1:9555".to_string(),
            "--max-blob-size".to_string(),
            "4096".to_string(),
        ];
        let cfg = ServerConfig::from_args_iter(args).unwrap();
        assert_eq!(cfg.bind_addr.port(), 9555);
        assert_eq!(cfg.server_name, "FromFile");
        assert!(!cfg.enable_mdns);
        assert_eq!(cfg.blob_ttl_hours, 24);
        assert_eq!(cfg.max_blob_size, 4096);
        assert_eq!(cfg.cleanup_interval_secs, 600);
        assert_eq!(cfg.max_storage_bytes, 20 * 1024 * 1024 * 1024);
        assert_eq!(cfg.max_storage_per_user_bytes, 4 * 1024 * 1024 * 1024);
    }

    #[test]
    fn rejects_ipv6_bind_addr() {
        let err = parse_ipv4_bind_addr("[::]:8443").unwrap_err();
        assert!(err.to_string().contains("IPv4"));
    }
}

fn parse_ipv4_bind_addr(value: &str) -> anyhow::Result<SocketAddr> {
    let addr: SocketAddr = value.trim().parse()?;
    if !addr.is_ipv4() {
        anyhow::bail!("仅支持 IPv4 监听地址（例如 0.0.0.0:8443）");
    }
    Ok(addr)
}
