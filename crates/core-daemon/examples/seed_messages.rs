//! Development helper: seed a local profile with synthetic messages for UI stress checks.

use std::path::Path;
use std::time::{SystemTime, UNIX_EPOCH};

use anyhow::Result;
use core_daemon::local_db::{LocalDb, StoredMessage};
use core_daemon::vault;
use core_daemon::wire::ContentPayload;

fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

fn main() -> Result<()> {
    let mut args = std::env::args().skip(1);
    let data_dir = args.next().expect("usage: seed_messages <data-dir> [count] [conv-id]");
    let count: usize = args.next().unwrap_or_else(|| "10000".into()).parse()?;
    let conv_id = args
        .next()
        .unwrap_or_else(|| "direct:alice".into());

    let vault = vault::load_or_create_vault_key(Path::new(&data_dir))?;
    let db = LocalDb::open(&Path::new(&data_dir).join("messages.db"), vault)?;
    let base = now_ms() - count as i64 * 1_000;

    for i in 0..count {
        let text = format!("压测消息 {i:05}：用于验证一万条消息下的滚动与内存表现。");
        let payload = ContentPayload::text(&text);
        let msg = StoredMessage {
            msg_uuid: format!("stress-{i:05}"),
            conv_id: conv_id.clone(),
            sender_id: "alice".into(),
            sender_name: "Alice".into(),
            msg_type: "Text".into(),
            content_json: serde_json::to_string(&payload)?,
            send_status: "Received".into(),
            created_at_ms: base + i as i64 * 1_000,
            ..Default::default()
        };
        db.insert_message(&msg, &text, false, false)?;
    }
    println!("seeded {count} messages into {conv_id}");
    Ok(())
}
