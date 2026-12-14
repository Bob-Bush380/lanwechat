use std::path::PathBuf;
use std::sync::Arc;

use core_daemon::{app_core, ipc_server};
use rand::RngCore;
use shared_proto::ipc;
use tokio::sync::broadcast;

fn default_data_dir() -> PathBuf {
    if let Ok(custom) = std::env::var("LANWECHAT_DATA_DIR") {
        let trimmed = custom.trim();
        if !trimmed.is_empty() {
            return PathBuf::from(trimmed);
        }
    }
    #[cfg(windows)]
    {
        if let Ok(profile) = std::env::var("USERPROFILE") {
            let docs = PathBuf::from(&profile).join("Documents");
            if docs.is_dir() || PathBuf::from(&profile).is_dir() {
                return docs.join("lanchat");
            }
        }
        if let Ok(onedrive) = std::env::var("OneDrive") {
            let docs = PathBuf::from(onedrive).join("Documents");
            if docs.is_dir() {
                return docs.join("lanchat");
            }
        }
        if let (Ok(drive), Ok(path)) = (std::env::var("HOMEDRIVE"), std::env::var("HOMEPATH")) {
            return PathBuf::from(format!("{drive}{path}"))
                .join("Documents")
                .join("lanchat");
        }
        if let Ok(appdata) = std::env::var("APPDATA") {
            return PathBuf::from(appdata).join("lanchat");
        }
    }
    #[cfg(target_os = "macos")]
    {
        if let Ok(home) = std::env::var("HOME") {
            return PathBuf::from(home).join("Documents").join("lanchat");
        }
    }
    if let Ok(xdg_docs) = std::env::var("XDG_DOCUMENTS_DIR") {
        let trimmed = xdg_docs.trim();
        if !trimmed.is_empty() {
            return PathBuf::from(trimmed).join("lanchat");
        }
    }
    if let Ok(home) = std::env::var("HOME") {
        let home_path = PathBuf::from(&home);
        let user_dirs = home_path.join(".config/user-dirs.dirs");
        if let Ok(contents) = std::fs::read_to_string(user_dirs) {
            for line in contents.lines() {
                let line = line.trim();
                if let Some(rest) = line.strip_prefix("XDG_DOCUMENTS_DIR=") {
                    let val = rest.trim().trim_matches('"').trim_matches('\'');
                    let expanded = if let Some(sub) = val.strip_prefix("$HOME/") {
                        home_path.join(sub)
                    } else if val == "$HOME" {
                        home_path.clone()
                    } else {
                        PathBuf::from(val)
                    };
                    if !val.is_empty() {
                        return expanded.join("lanchat");
                    }
                }
            }
        }
        let cn_docs = home_path.join("文档");
        let en_docs = home_path.join("Documents");
        if cn_docs.is_dir() && !en_docs.is_dir() {
            return cn_docs.join("lanchat");
        }
        return en_docs.join("lanchat");
    }
    PathBuf::from("./lanchat")
}

fn default_endpoint() -> String {
    #[cfg(windows)]
    {
        r"\\.\pipe\lanwechat-core-v1".to_string()
    }
    #[cfg(unix)]
    {
        let runtime = std::env::var("XDG_RUNTIME_DIR").unwrap_or_else(|_| "/tmp".into());
        format!("{runtime}/lanwechat-core-{}.sock", unsafe { libc_uid() })
    }
}

#[cfg(unix)]
unsafe fn libc_uid() -> u32 {
    // Avoid an extra dependency: read the effective UID from /proc/self/status.
    std::fs::read_to_string("/proc/self/status")
        .ok()
        .and_then(|s| {
            s.lines()
                .find(|l| l.starts_with("Uid:"))
                .and_then(|l| l.split_whitespace().nth(2))
                .and_then(|v| v.parse().ok())
        })
        .unwrap_or(0)
}

fn load_or_create_token(path: &std::path::Path) -> anyhow::Result<String> {
    if path.exists() {
        let token = std::fs::read_to_string(path)?.trim().to_string();
        if token.len() >= 32 {
            return Ok(token);
        }
    }
    let mut raw = [0u8; 32];
    rand::rngs::OsRng.fill_bytes(&mut raw);
    let token = hex::encode(raw);
    if let Some(parent) = path.parent() {
        std::fs::create_dir_all(parent)?;
    }
    std::fs::write(path, &token)?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        let _ = std::fs::set_permissions(path, std::fs::Permissions::from_mode(0o600));
    }
    Ok(token)
}

#[tokio::main]
async fn main() -> anyhow::Result<()> {
    tracing_subscriber::fmt()
        .with_env_filter(
            tracing_subscriber::EnvFilter::try_from_default_env()
                .unwrap_or_else(|_| tracing_subscriber::EnvFilter::new("info")),
        )
        .init();

    let mut data_dir = default_data_dir();
    let mut endpoint = default_endpoint();
    let mut token_override: Option<String> = None;

    let args: Vec<String> = std::env::args().skip(1).collect();
    let mut i = 0;
    while i < args.len() {
        match args[i].as_str() {
            "--data-dir" => {
                if let Some(v) = args.get(i + 1) {
                    data_dir = PathBuf::from(v);
                    i += 1;
                }
            }
            "--ipc-endpoint" => {
                if let Some(v) = args.get(i + 1) {
                    endpoint = v.clone();
                    i += 1;
                }
            }
            "--token" => {
                if let Some(v) = args.get(i + 1) {
                    token_override = Some(v.clone());
                    i += 1;
                }
            }
            "--version" | "-V" => {
                println!("lanwechat-core {}", env!("CARGO_PKG_VERSION"));
                return Ok(());
            }
            "--help" | "-h" => {
                println!(
                    "LanWeChat core daemon\n\nUsage: wechat-core [--data-dir <path>] [--ipc-endpoint <path>] [--token <t>]"
                );
                return Ok(());
            }
            other => tracing::warn!(arg = other, "ignoring unknown argument"),
        }
        i += 1;
    }

    std::fs::create_dir_all(&data_dir)?;
    let token_path = data_dir.join("ipc.token");
    let token = match token_override {
        Some(t) if t.len() >= 16 => t,
        _ => load_or_create_token(&token_path)?,
    };

    let (events_tx, _) = broadcast::channel::<ipc::CoreEvent>(2048);
    let core = app_core::AppCore::new(data_dir.clone(), events_tx)?;
    tracing::info!(data_dir = %data_dir.display(), endpoint = %endpoint, "LanWeChat core starting");

    ipc_server::run(Arc::clone(&core), endpoint, token).await
}
