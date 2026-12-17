//! Attachment TTL / cleanup / quota integration tests.
//!
//! Covers: 7-day retention metadata from upload time, downloads within TTL,
//! lazy FILE_EXPIRED rejection before cleanup, FILE_NOT_FOUND after cleanup,
//! idempotent cleanup that never touches message/account/backup data,
//! deferred cleanup during active transfers, storage quotas, and that local
//! migration backups contain metadata only (no attachment ciphertext blobs).

use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};

use core_daemon::app_core::AppCore;
use relay_server::config::{DirectoryMode, ServerConfig};
use relay_server::db::BlobRecord;
use relay_server::start_relay_server;
use relay_server::state::{now_secs, BlobAccessError};
use shared_proto::ipc;
use tokio::sync::broadcast;

struct TestRelay {
    addr: String,
    fingerprint: String,
    data_dir: PathBuf,
    state: Arc<relay_server::state::AppState>,
    handle: tokio::task::JoinHandle<()>,
}

impl Drop for TestRelay {
    fn drop(&mut self) {
        self.handle.abort();
    }
}

async fn boot_relay(_root: &Path, cfg: ServerConfig) -> TestRelay {
    let data_dir = cfg.data_dir.clone();
    let running = start_relay_server(cfg).await.expect("relay start");
    TestRelay {
        addr: format!("127.0.0.1:{}", running.local_addr.port()),
        fingerprint: running.cert_fingerprint,
        data_dir,
        state: running.state,
        handle: running.handle,
    }
}

fn relay_cfg(root: &Path) -> ServerConfig {
    ServerConfig {
        bind_addr: "127.0.0.1:0".parse().unwrap(),
        data_dir: root.join("relay"),
        directory_mode: DirectoryMode::LanVisible,
        enable_mdns: false,
        server_name: "it-relay".into(),
        ..ServerConfig::default()
    }
}

fn new_core(dir: &Path) -> Arc<AppCore> {
    let (tx, _rx) = broadcast::channel(4096);
    AppCore::new(dir.to_path_buf(), tx).expect("core new")
}

async fn wait_online(core: &Arc<AppCore>, timeout: Duration) {
    let started = Instant::now();
    while started.elapsed() < timeout {
        if core.connection_state() == "online" {
            return;
        }
        tokio::time::sleep(Duration::from_millis(100)).await;
    }
    panic!("core did not come online, state={}", core.connection_state());
}

async fn setup_pair(root: &Path, cfg: ServerConfig) -> (TestRelay, Arc<AppCore>, Arc<AppCore>) {
    let _ = tracing_subscriber::fmt()
        .with_env_filter(tracing_subscriber::EnvFilter::from_default_env())
        .with_test_writer()
        .try_init();
    let relay = boot_relay(root, cfg).await;
    let alice = new_core(&root.join("alice"));
    let bob = new_core(&root.join("bob"));
    alice
        .register_account("alice", "Alice", &relay.addr, &relay.fingerprint, "alice-pass")
        .await
        .expect("register alice");
    bob.register_account("bob", "Bob", &relay.addr, &relay.fingerprint, "bob-pass")
        .await
        .expect("register bob");
    wait_online(&alice, Duration::from_secs(10)).await;
    wait_online(&bob, Duration::from_secs(10)).await;
    alice.add_contact("bob", "Bob").await.expect("alice adds bob");
    bob.add_contact("alice", "Alice").await.expect("bob adds alice");
    (relay, alice, bob)
}

async fn wait_for_text(
    core: &Arc<AppCore>,
    conv_id: &str,
    needle: &str,
    timeout: Duration,
) -> Option<ipc::Message> {
    let started = Instant::now();
    while started.elapsed() < timeout {
        let (msgs, _) = core.list_messages(conv_id, 0, 200).expect("list messages");
        if let Some(m) = msgs.into_iter().find(|m| m.text == needle) {
            return Some(m);
        }
        tokio::time::sleep(Duration::from_millis(120)).await;
    }
    None
}

async fn wait_attachment_state(
    core: &Arc<AppCore>,
    attachment_id: &str,
    state: &str,
    timeout: Duration,
) -> ipc::Attachment {
    let started = Instant::now();
    while started.elapsed() < timeout {
        if let Some(a) = core
            .list_attachments("")
            .expect("list attachments")
            .into_iter()
            .find(|a| a.attachment_id == attachment_id && a.transfer_state == state)
        {
            return a;
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    panic!("attachment {attachment_id} did not reach state {state}");
}

async fn wait_attachment_by_name(
    core: &Arc<AppCore>,
    file_name: &str,
    state: &str,
    timeout: Duration,
) -> ipc::Attachment {
    let started = Instant::now();
    while started.elapsed() < timeout {
        if let Some(a) = core
            .list_attachments("")
            .expect("list attachments")
            .into_iter()
            .find(|a| a.file_name == file_name && a.transfer_state == state)
        {
            return a;
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    panic!("attachment {file_name} did not reach state {state}");
}

async fn send_file(core: &Arc<AppCore>, conv_id: &str, path: &Path) {
    core.send_attachment(&ipc::SendAttachment {
        conv_id: conv_id.into(),
        path: path.to_string_lossy().into_owned(),
        kind: "file".into(),
        caption: String::new(),
        thumb_path: String::new(),
        width: 0,
        height: 0,
    })
    .await
    .expect("send attachment");
}

fn force_expiry(relay: &TestRelay, blob_id: &str) {
    let conn = rusqlite::Connection::open(relay.data_dir.join("relay.db")).unwrap();
    conn.busy_timeout(Duration::from_secs(5)).unwrap();
    conn.execute(
        "UPDATE blob_objects SET expires_at = 0 WHERE blob_id = ?1",
        rusqlite::params![blob_id],
    )
    .unwrap();
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn attachment_ttl_expiry_cleanup_and_message_preservation() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path(), relay_cfg(tmp.path())).await;

    // Text history must survive attachment expiry/cleanup untouched.
    let text_marker = "IT-TTL-TEXT-PERMANENT 7c1a 历史文本永久保留";
    alice
        .send_text(&ipc::SendText {
            conv_id: "direct:bob".into(),
            text: text_marker.into(),
            reply_to_uuid: String::new(),
            mentioned_ids: Vec::new(),
            at_all: false,
        })
        .await
        .unwrap();
    wait_for_text(&bob, "direct:alice", text_marker, Duration::from_secs(10))
        .await
        .expect("bob receives text");

    // Attachment upload/download works inside the 7-day window.
    let marker = b"IT-TTL-ATTACHMENT-CANARY";
    let mut data = vec![0u8; 300_000];
    rand::RngCore::fill_bytes(&mut rand::rngs::OsRng, &mut data);
    data[..marker.len()].copy_from_slice(marker);
    let src = tmp.path().join("ttl-payload.bin");
    std::fs::write(&src, &data).unwrap();
    send_file(&alice, "direct:bob", &src).await;

    let alice_att = wait_attachment_by_name(&alice, "ttl-payload.bin", "Completed", Duration::from_secs(30)).await;
    let bob_att = wait_attachment_by_name(&bob, "ttl-payload.bin", "Completed", Duration::from_secs(40)).await;
    assert!(Path::new(&bob_att.local_path).is_file(), "bob local file missing");
    assert_eq!(std::fs::read(&bob_att.local_path).unwrap(), data, "downloaded bytes mismatch");

    // Relay metadata records upload-time TTL (7 days) and MIME type.
    let rec = relay
        .state
        .db
        .get_blob(&alice_att.blob_id)
        .unwrap()
        .expect("blob metadata");
    assert!(rec.completed && !rec.deleting);
    assert!(rec.created_at > 0, "created_at must be server upload time");
    assert_eq!(rec.expires_at, rec.created_at + 168 * 3600, "TTL must be 7 days from upload");
    assert!(rec.expires_at > rec.created_at);
    assert_eq!(rec.mime_type, "application/octet-stream");
    assert!(rec.ciphertext_size >= data.len() as u64);
    assert_eq!(rec.total_size, data.len() as u64);

    // Simulate expiry WITHOUT running the janitor first: download must be
    // rejected lazily with FILE_EXPIRED and must not return ciphertext.
    force_expiry(&relay, &bob_att.blob_id);
    let _ = std::fs::remove_file(&bob_att.local_path);
    bob.attachment_action(&bob_att.attachment_id, "retry").await.unwrap();
    let expired = wait_attachment_state(&bob, &bob_att.attachment_id, "Failed", Duration::from_secs(20)).await;
    assert!(
        expired.error.contains("FILE_EXPIRED"),
        "expected FILE_EXPIRED, got: {}",
        expired.error
    );
    assert!(expired.error.contains("7 天保留期"), "missing user prompt: {}", expired.error);
    assert!(!Path::new(&bob_att.local_path).is_file(), "no half file should be produced");

    // Message record and metadata remain visible after expiry failure.
    let (msgs_before_cleanup, _) = bob.list_messages("direct:alice", 0, 100).unwrap();
    assert!(msgs_before_cleanup.iter().any(|m| m.text == text_marker));
    assert!(msgs_before_cleanup.iter().any(|m| {
        m.attachment
            .as_ref()
            .is_some_and(|a| a.file_name == "ttl-payload.bin")
    }));

    // Cleanup removes ciphertext + blob metadata idempotently and leaves
    // messages, accounts and backup tables untouched.
    let storage_path = rec.storage_path.clone();
    relay_server::run_janitor_once(&relay.state);
    relay_server::run_janitor_once(&relay.state); // second pass is a no-op
    assert!(relay.state.db.get_blob(&bob_att.blob_id).unwrap().is_none());
    assert!(!Path::new(&storage_path).exists(), "ciphertext directory must be purged");
    assert!(relay.state.db.get_user("alice").unwrap().is_some());
    assert!(relay.state.db.get_user("bob").unwrap().is_some());
    let (bob_msgs, _) = bob.list_messages("direct:alice", 0, 100).unwrap();
    assert!(bob_msgs.iter().any(|m| m.text == text_marker), "text message must be preserved");
    assert!(
        bob_msgs.iter().any(|m| m.attachment.as_ref().is_some_and(|a| a.file_name == "ttl-payload.bin")),
        "attachment message record/metadata must remain"
    );
    let (alice_msgs, _) = alice.list_messages("direct:bob", 0, 100).unwrap();
    assert!(alice_msgs.iter().any(|m| m.text == text_marker));

    // After metadata is purged, a download request reports FILE_NOT_FOUND.
    bob.attachment_action(&bob_att.attachment_id, "retry").await.unwrap();
    let gone = wait_attachment_state(&bob, &bob_att.attachment_id, "Failed", Duration::from_secs(20)).await;
    assert!(
        gone.error.contains("FILE_NOT_FOUND"),
        "expected FILE_NOT_FOUND, got: {}",
        gone.error
    );

    // Relay still holds no plaintext markers after cleanup.
    let scan = |needle: &[u8]| -> bool {
        let mut stack = vec![relay.data_dir.clone()];
        while let Some(p) = stack.pop() {
            let Ok(meta) = std::fs::metadata(&p) else { continue };
            if meta.is_dir() {
                if let Ok(rd) = std::fs::read_dir(&p) {
                    for e in rd.flatten() {
                        stack.push(e.path());
                    }
                }
            } else if meta.is_file() {
                if let Ok(bytes) = std::fs::read(&p) {
                    if bytes.windows(needle.len()).any(|w| w == needle) {
                        return true;
                    }
                }
            }
        }
        false
    };
    assert!(!scan(marker), "attachment plaintext leaked to relay");
}

async fn assert_quota_rejected(root: &Path, max_global: u64, max_per_user: u64) {
    let mut cfg = relay_cfg(root);
    cfg.max_storage_bytes = max_global;
    cfg.max_storage_per_user_bytes = max_per_user;
    let (_relay, alice, _bob) = setup_pair(root, cfg).await;

    let src = root.join("over-quota.bin");
    std::fs::write(&src, vec![7u8; 200 * 1024]).unwrap();
    send_file(&alice, "direct:bob", &src).await;
    let failed = wait_attachment_by_name(&alice, "over-quota.bin", "Failed", Duration::from_secs(20)).await;
    assert!(
        failed.error.contains("FILE_QUOTA_EXCEEDED"),
        "expected FILE_QUOTA_EXCEEDED, got: {}",
        failed.error
    );
    assert!(failed.error.contains("配额"), "missing quota prompt: {}", failed.error);
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn upload_rejected_when_per_user_or_global_quota_exceeded() {
    let tmp = tempfile::tempdir().unwrap();
    assert_quota_rejected(&tmp.path().join("per-user"), 10 * 1024 * 1024, 64 * 1024).await;
    assert_quota_rejected(&tmp.path().join("global"), 64 * 1024, 10 * 1024 * 1024).await;
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn cleanup_defers_while_transfer_active_and_retries_idempotently() {
    let tmp = tempfile::tempdir().unwrap();
    let relay = boot_relay(tmp.path(), relay_cfg(tmp.path())).await;
    let state = relay.state.clone();

    let blob_id = "active-transfer-blob";
    let dir = state.blob_dir.join(blob_id);
    std::fs::create_dir_all(&dir).unwrap();
    std::fs::write(dir.join("blob.enc"), vec![0xAAu8; 64]).unwrap();
    let created = now_secs();
    state
        .db
        .create_blob(&BlobRecord {
            blob_id: blob_id.into(),
            uploader_id: "alice".into(),
            total_size: 48,
            chunk_size: 1024,
            chunk_count: 1,
            storage_path: dir.to_string_lossy().into_owned(),
            completed: true,
            expires_at: created + 600,
            created_at: created,
            mime_type: "application/octet-stream".into(),
            ciphertext_size: 64,
            deleting: false,
        })
        .unwrap();

    // Simulate an in-flight download holding the guard, then expire the blob.
    let (_rec, guard) = state.acquire_blob_access(blob_id, true).unwrap();
    {
        let conn = rusqlite::Connection::open(relay.data_dir.join("relay.db")).unwrap();
        conn.busy_timeout(Duration::from_secs(5)).unwrap();
        conn.execute(
            "UPDATE blob_objects SET expires_at = 0 WHERE blob_id = ?1",
            rusqlite::params![blob_id],
        )
        .unwrap();
    }

    relay_server::run_janitor_once(&state);
    let deferred = state.db.get_blob(blob_id).unwrap().expect("deferred row kept");
    assert!(deferred.deleting, "cleanup must mark deleting before removal");
    assert!(dir.join("blob.enc").is_file(), "active transfer data must stay readable");
    // New operations are blocked immediately once marked deleting.
    assert!(matches!(
        state.acquire_blob_access(blob_id, true),
        Err(BlobAccessError::Expired)
    ));

    drop(guard);
    relay_server::run_janitor_once(&state);
    assert!(state.db.get_blob(blob_id).unwrap().is_none(), "row removed after guard drop");
    assert!(!dir.exists(), "ciphertext removed after guard drop");
    // Retry is idempotent.
    relay_server::run_janitor_once(&state);
    assert!(state.db.get_blob(blob_id).unwrap().is_none());
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn migration_backup_excludes_attachment_blob_ciphertext() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path(), relay_cfg(tmp.path())).await;

    let text_marker = "IT-BACKUP-TEXT-KEEP 3d9e";
    alice
        .send_text(&ipc::SendText {
            conv_id: "direct:bob".into(),
            text: text_marker.into(),
            reply_to_uuid: String::new(),
            mentioned_ids: Vec::new(),
            at_all: false,
        })
        .await
        .unwrap();
    wait_for_text(&bob, "direct:alice", text_marker, Duration::from_secs(10))
        .await
        .expect("bob receives text");

    let before_path = tmp.path().join("before.lanwx");
    alice
        .export_migration_backup("alice-backup-pass-123", before_path.to_str().unwrap())
        .unwrap();
    let before_len = std::fs::metadata(&before_path).unwrap().len();

    let payload_len = 1024 * 1024;
    let mut data = vec![0u8; payload_len];
    rand::RngCore::fill_bytes(&mut rand::rngs::OsRng, &mut data);
    let src = tmp.path().join("big-payload.bin");
    std::fs::write(&src, &data).unwrap();
    send_file(&alice, "direct:bob", &src).await;
    let _alice_att = wait_attachment_by_name(&alice, "big-payload.bin", "Completed", Duration::from_secs(30)).await;
    let _bob_att = wait_attachment_by_name(&bob, "big-payload.bin", "Completed", Duration::from_secs(40)).await;

    let after_path = tmp.path().join("after.lanwx");
    alice
        .export_migration_backup("alice-backup-pass-123", after_path.to_str().unwrap())
        .unwrap();
    let after_len = std::fs::metadata(&after_path).unwrap().len();
    assert!(after_len > 0);
    assert!(
        after_len < before_len + 64 * 1024,
        "backup must only add attachment metadata, not ciphertext: before={before_len}, after={after_len}"
    );
    assert!(
        after_len < payload_len as u64 / 2,
        "backup unexpectedly contains attachment payload bytes: {after_len}"
    );

    // A new device restores history metadata/text without blob ciphertext.
    let fresh = new_core(&tmp.path().join("new-device"));
    fresh
        .import_backup(after_path.to_str().unwrap(), "alice-backup-pass-123")
        .await
        .unwrap();
    let (restored_msgs, _) = fresh.list_messages("direct:bob", 0, 200).unwrap();
    assert!(restored_msgs.iter().any(|m| m.text == text_marker));
    assert!(restored_msgs.iter().any(|m| {
        m.attachment
            .as_ref()
            .is_some_and(|a| a.file_name == "big-payload.bin" && !a.blob_id.is_empty())
    }));
    let _ = relay;
}
