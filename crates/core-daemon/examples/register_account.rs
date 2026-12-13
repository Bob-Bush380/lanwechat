//! Development helper: register a test account against a relay and exit.
//! Usage: register_account <data-dir> <user-id> <nickname> <relay-addr> [fingerprint]

use std::path::PathBuf;

use core_daemon::app_core::AppCore;
use tokio::sync::broadcast;

#[tokio::main]
async fn main() -> anyhow::Result<()> {
    let mut args = std::env::args().skip(1);
    let dir = args.next().expect("usage: register_account <data-dir> <user> <nick> <addr> [fp] [password]");
    let user = args.next().expect("user id");
    let nick = args.next().expect("nickname");
    let addr = args.next().expect("relay addr");
    let fp = args.next().unwrap_or_default();
    let password = args.next().unwrap_or_else(|| "changeme".to_string());
    let (tx, _rx) = broadcast::channel(256);
    let core = AppCore::new(PathBuf::from(dir), tx)?;
    core.register_account(&user, &nick, &addr, &fp, &password).await?;
    println!("registered {user} ({nick}) on {addr}");
    Ok(())
}
