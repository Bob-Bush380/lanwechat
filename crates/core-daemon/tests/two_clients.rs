//! Headless two-client integration tests for the blind relay + E2EE core.
//!
//! These tests boot a real relay-server on an ephemeral port and drive two
//! `AppCore` instances in-process. No Qt UI is involved, so they cover the
//! Milestone 2 acceptance gate: registration, X3DH session setup, Double
//! Ratchet messaging, offline delivery, group epoch removal and chunked
//! attachment transfer. They also assert that the relay's on-disk state never
//! contains message/file plaintext.

use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};

use core_daemon::app_core::AppCore;
use relay_server::config::{DirectoryMode, ServerConfig};
use relay_server::start_relay_server;
use shared_proto::ipc;
use tokio::sync::broadcast;

struct TestRelay {
    addr: String,
    fingerprint: String,
    data_dir: PathBuf,
    handle: tokio::task::JoinHandle<()>,
}

impl Drop for TestRelay {
    fn drop(&mut self) {
        self.handle.abort();
    }
}

async fn boot_relay(root: &Path) -> TestRelay {
    let data_dir = root.join("relay");
    let cfg = ServerConfig {
        bind_addr: "127.0.0.1:0".parse().unwrap(),
        data_dir: data_dir.clone(),
        directory_mode: DirectoryMode::LanVisible,
        enable_mdns: false,
        server_name: "it-relay".into(),
        ..ServerConfig::default()
    };
    let running = start_relay_server(cfg).await.expect("relay start");
    TestRelay {
        addr: format!("127.0.0.1:{}", running.local_addr.port()),
        fingerprint: running.cert_fingerprint,
        data_dir,
        handle: running.handle,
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

fn send_text(conv_id: &str, text: &str) -> ipc::SendText {
    ipc::SendText {
        conv_id: conv_id.into(),
        text: text.into(),
        reply_to_uuid: String::new(),
        mentioned_ids: Vec::new(),
        at_all: false,
    }
}

fn scan_for_plaintext(dir: &Path, needle: &[u8]) -> Vec<PathBuf> {
    let mut hits = Vec::new();
    let mut stack = vec![dir.to_path_buf()];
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
                    hits.push(p);
                }
            }
        }
    }
    hits
}

async fn setup_pair(root: &Path) -> (TestRelay, Arc<AppCore>, Arc<AppCore>) {
    let _ = tracing_subscriber::fmt()
        .with_env_filter(tracing_subscriber::EnvFilter::from_default_env())
        .with_test_writer()
        .try_init();
    let relay = boot_relay(root).await;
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

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn direct_text_offline_delivery_and_relay_blindness() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path()).await;

    let online_marker = "IT-ONLINE-9f1c7e2a 你好，盲中继";
    alice
        .send_text(&send_text("direct:bob", online_marker))
        .await
        .expect("send online");
    let got = wait_for_text(&bob, "direct:alice", online_marker, Duration::from_secs(10))
        .await
        .expect("bob receives online message");
    assert_eq!(got.sender_id, "alice");
    assert_eq!(got.send_status, "Received");

    // Bob goes offline; the relay must queue ciphertext and flush it on login.
    bob.logout().await;
    tokio::time::sleep(Duration::from_millis(400)).await;
    let offline_marker = "IT-OFFLINE-4b8d 离线补发";
    alice
        .send_text(&send_text("direct:bob", offline_marker))
        .await
        .expect("send offline");
    tokio::time::sleep(Duration::from_millis(800)).await;
    assert!(
        wait_for_text(&bob, "direct:alice", offline_marker, Duration::from_millis(300))
            .await
            .is_none(),
        "offline message must not appear before login"
    );

    bob.login("bob", "bob-pass").await.expect("bob relogin");
    wait_online(&bob, Duration::from_secs(10)).await;
    let got = wait_for_text(&bob, "direct:alice", offline_marker, Duration::from_secs(15))
        .await
        .expect("bob receives queued message after relogin");
    assert_eq!(got.sender_id, "alice");

    // Blind relay: neither SQLite metadata nor any stored file may contain the
    // message markers in plaintext.
    let hits = scan_for_plaintext(&relay.data_dir, online_marker.as_bytes());
    assert!(hits.is_empty(), "online plaintext leaked to relay: {hits:?}");
    let hits = scan_for_plaintext(&relay.data_dir, offline_marker.as_bytes());
    assert!(hits.is_empty(), "offline plaintext leaked to relay: {hits:?}");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn group_sender_keys_and_removed_member_cannot_decrypt() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path()).await;

    let group = alice
        .create_group("集成测试群", &["bob".to_string()])
        .await
        .expect("create group");
    let conv = format!("group:{}", group.group_id);

    // The signed group state travels over the existing 1:1 channel.
    let started = Instant::now();
    while started.elapsed() < Duration::from_secs(8) {
        if bob
            .list_groups()
            .unwrap()
            .iter()
            .any(|g| g.group_id == group.group_id)
        {
            break;
        }
        tokio::time::sleep(Duration::from_millis(120)).await;
    }
    assert_eq!(bob.list_groups().unwrap().len(), 1, "bob learns group state");

    let before = "GROUP-BEFORE 群消息一";
    alice
        .send_text(&send_text(&conv, before))
        .await
        .expect("group send before removal");
    wait_for_text(&bob, &conv, before, Duration::from_secs(10))
        .await
        .expect("bob receives group message before removal");

    alice
        .group_member_op(&group.group_id, "remove", &["bob".to_string()])
        .await
        .expect("remove bob");

    // Give fanout a moment to observe the new epoch, then send on epoch 2.
    let after = "GROUP-AFTER 新 epoch 消息";
    alice
        .send_text(&send_text(&conv, after))
        .await
        .expect("group send after removal");
    tokio::time::sleep(Duration::from_secs(3)).await;
    assert!(
        wait_for_text(&bob, &conv, after, Duration::from_millis(300))
            .await
            .is_none(),
        "removed member must not receive/decrypt post-removal group messages"
    );

    let hits = scan_for_plaintext(&relay.data_dir, before.as_bytes());
    assert!(hits.is_empty(), "group plaintext leaked to relay: {hits:?}");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn chunked_attachment_roundtrip_and_relay_blindness() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path()).await;

    let marker = b"IT-FILE-CANARY-7c3e91 PLAINTEXT-MARKER";
    let mut data = vec![0u8; 2_500_000]; // three 1 MiB chunks
    rand::RngCore::fill_bytes(&mut rand::rngs::OsRng, &mut data);
    data[..marker.len()].copy_from_slice(marker);
    let src = tmp.path().join("payload.bin");
    std::fs::write(&src, &data).unwrap();

    alice
        .send_attachment(&ipc::SendAttachment {
            conv_id: "direct:bob".into(),
            path: src.to_string_lossy().into_owned(),
            kind: "file".into(),
            caption: "集成测试文件".into(),
            thumb_path: String::new(),
            width: 0,
            height: 0,
        })
        .await
        .expect("send attachment");

    // Alice's upload task must reach Completed.
    let started = Instant::now();
    let mut uploaded = false;
    while started.elapsed() < Duration::from_secs(30) {
        let (msgs, _) = alice.list_messages("direct:bob", 0, 50).unwrap();
        if let Some(a) = msgs.iter().filter_map(|m| m.attachment.as_ref()).next() {
            if a.transfer_state == "Completed" {
                uploaded = true;
                break;
            }
        }
        tokio::time::sleep(Duration::from_millis(200)).await;
    }
    assert!(uploaded, "upload did not complete");

    // Bob receives the descriptor and downloads/decrypts all chunks.
    let started = Instant::now();
    let mut received: Option<ipc::Attachment> = None;
    while started.elapsed() < Duration::from_secs(40) {
        let (msgs, _) = bob.list_messages("direct:alice", 0, 50).unwrap();
        if let Some(a) = msgs
            .iter()
            .filter_map(|m| m.attachment.as_ref())
            .find(|a| a.transfer_state == "Completed")
        {
            received = Some(a.clone());
            break;
        }
        tokio::time::sleep(Duration::from_millis(250)).await;
    }
    let att = received.expect("bob download did not complete");
    let local = PathBuf::from(&att.local_path);
    assert!(local.is_file(), "downloaded file missing: {}", att.local_path);
    let got = std::fs::read(&local).unwrap();
    assert_eq!(got.len(), data.len(), "downloaded size mismatch");
    assert!(got == data, "downloaded bytes differ from source");

    let hits = scan_for_plaintext(&relay.data_dir, marker);
    assert!(hits.is_empty(), "file plaintext leaked to relay: {hits:?}");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn revoke_file_purges_relay_blob_and_notifies_peer() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path()).await;

    let src = tmp.path().join("revoke-me.bin");
    let mut data = vec![0u8; 300_000];
    rand::RngCore::fill_bytes(&mut rand::rngs::OsRng, &mut data);
    std::fs::write(&src, &data).unwrap();

    alice
        .send_attachment(&ipc::SendAttachment {
            conv_id: "direct:bob".into(),
            path: src.to_string_lossy().into_owned(),
            kind: "file".into(),
            caption: String::new(),
            thumb_path: String::new(),
            width: 0,
            height: 0,
        })
        .await
        .expect("send attachment");

    let started = Instant::now();
    let mut target: Option<(String, String)> = None;
    while started.elapsed() < Duration::from_secs(30) {
        let (msgs, _) = alice.list_messages("direct:bob", 0, 50).unwrap();
        if let Some(m) = msgs.iter().find(|m| m.attachment.is_some()) {
            if let Some(a) = m.attachment.as_ref() {
                if a.transfer_state == "Completed" && !a.blob_id.is_empty() {
                    target = Some((m.msg_uuid.clone(), a.blob_id.clone()));
                    break;
                }
            }
        }
        tokio::time::sleep(Duration::from_millis(200)).await;
    }
    let (msg_uuid, blob_id) = target.expect("upload did not complete");

    let blob_dir = relay.data_dir.join("blobs");
    assert!(
        blob_dir.join(&blob_id).is_dir(),
        "relay should hold the uploaded ciphertext"
    );

    // Bob must have fetched it before the revoke, otherwise the test proves nothing.
    let started = Instant::now();
    let mut bob_downloaded = false;
    while started.elapsed() < Duration::from_secs(30) {
        let (msgs, _) = bob.list_messages("direct:alice", 0, 50).unwrap();
        if let Some(m) = msgs.iter().find(|m| m.msg_uuid == msg_uuid) {
            if let Some(a) = m.attachment.as_ref() {
                if a.transfer_state == "Completed" {
                    bob_downloaded = true;
                    break;
                }
            }
        }
        tokio::time::sleep(Duration::from_millis(200)).await;
    }
    assert!(bob_downloaded, "bob should have downloaded the file");

    alice.revoke(&msg_uuid).await.expect("revoke");

    let started = Instant::now();
    let mut purged = false;
    while started.elapsed() < Duration::from_secs(10) {
        if !blob_dir.join(&blob_id).exists() {
            purged = true;
            break;
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    assert!(
        purged,
        "revoking a file must delete its ciphertext from the relay"
    );

    let started = Instant::now();
    let mut bob_revoked = false;
    while started.elapsed() < Duration::from_secs(10) {
        let (msgs, _) = bob.list_messages("direct:alice", 0, 50).unwrap();
        if let Some(m) = msgs.iter().find(|m| m.msg_uuid == msg_uuid) {
            if m.is_revoked {
                bob_revoked = true;
                break;
            }
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    assert!(bob_revoked, "peer must observe the revoke");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn revoke_signal_is_queued_for_offline_peer() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path()).await;

    let marker = "IT-REVOKE-OFFLINE 7b1d 离线撤回";
    alice
        .send_text(&send_text("direct:bob", marker))
        .await
        .expect("send");
    let msg = wait_for_text(&bob, "direct:alice", marker, Duration::from_secs(10))
        .await
        .expect("bob receives message");

    bob.logout().await;
    tokio::time::sleep(Duration::from_millis(500)).await;

    alice.revoke(&msg.msg_uuid).await.expect("revoke");

    // The relay has to keep the RevokeSignal until bob reconnects.
    let relay_db = relay_server::db::RelayDb::open(&relay.data_dir.join("relay.db")).unwrap();
    let started = Instant::now();
    let mut queued = false;
    while started.elapsed() < Duration::from_secs(5) {
        if relay_db
            .fetch_revokes("bob")
            .map(|rows| !rows.is_empty())
            .unwrap_or(false)
        {
            queued = true;
            break;
        }
        tokio::time::sleep(Duration::from_millis(100)).await;
    }
    assert!(queued, "relay should queue the revoke for an offline peer");

    bob.login("bob", "bob-pass").await.expect("bob relogin");
    wait_online(&bob, Duration::from_secs(10)).await;

    let started = Instant::now();
    let mut revoked = false;
    while started.elapsed() < Duration::from_secs(10) {
        let (msgs, _) = bob.list_messages("direct:alice", 0, 200).unwrap();
        if let Some(m) = msgs.iter().find(|m| m.msg_uuid == msg.msg_uuid) {
            if m.is_revoked {
                revoked = true;
                break;
            }
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    assert!(
        revoked,
        "offline peer must learn about the revoke after reconnecting"
    );

    let started = Instant::now();
    let mut drained = false;
    while started.elapsed() < Duration::from_secs(5) {
        if relay_db
            .fetch_revokes("bob")
            .map(|rows| rows.is_empty())
            .unwrap_or(false)
        {
            drained = true;
            break;
        }
        tokio::time::sleep(Duration::from_millis(100)).await;
    }
    assert!(drained, "replayed revoke should be removed from the queue");
}
