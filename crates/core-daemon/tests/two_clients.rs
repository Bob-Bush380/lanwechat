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
async fn message_revoke_is_disabled() {
    let tmp = tempfile::tempdir().unwrap();
    let (_relay, alice, bob) = setup_pair(tmp.path()).await;

    let marker = "IT-NO-REVOKE 9f2a 不撤回";
    alice
        .send_text(&send_text("direct:bob", marker))
        .await
        .expect("send");
    let msg = wait_for_text(&bob, "direct:alice", marker, Duration::from_secs(10))
        .await
        .expect("bob receives message");

    let err = alice
        .revoke(&msg.msg_uuid)
        .await
        .expect_err("revoke must be rejected");
    assert!(err.to_string().contains("撤回"), "unexpected error: {err}");

    // Both sides keep the original message intact.
    let alice_seen = alice
        .list_messages("direct:bob", 0, 50)
        .unwrap()
        .0
        .into_iter()
        .find(|m| m.msg_uuid == msg.msg_uuid)
        .expect("alice still has message");
    assert!(!alice_seen.is_revoked);
    assert_eq!(alice_seen.text, marker);
    let bob_seen = bob
        .list_messages("direct:alice", 0, 50)
        .unwrap()
        .0
        .into_iter()
        .find(|m| m.msg_uuid == msg.msg_uuid)
        .expect("bob still has message");
    assert!(!bob_seen.is_revoked);
    assert_eq!(bob_seen.text, marker);
}

async fn wait_for_group(core: &Arc<AppCore>, group_id: &str, timeout: Duration) -> bool {
    let started = Instant::now();
    while started.elapsed() < timeout {
        if core
            .list_groups()
            .unwrap()
            .iter()
            .any(|g| g.group_id == group_id)
        {
            return true;
        }
        tokio::time::sleep(Duration::from_millis(120)).await;
    }
    false
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn auto_discovers_lan_users_and_only_self_chosen_group_applies() {
    let tmp = tempfile::tempdir().unwrap();
    let relay = boot_relay(tmp.path()).await;
    let alice = new_core(&tmp.path().join("alice"));
    let bob = new_core(&tmp.path().join("bob"));
    alice
        .register_account("alice", "Alice", &relay.addr, &relay.fingerprint, "alice-pass")
        .await
        .expect("register alice");
    bob.register_account("bob", "Bob", &relay.addr, &relay.fingerprint, "bob-pass")
        .await
        .expect("register bob");
    wait_online(&alice, Duration::from_secs(10)).await;
    wait_online(&bob, Duration::from_secs(10)).await;

    // No manual add_contact: directory discovery populates contacts on both sides.
    let alice_contacts = alice.list_contacts_refreshed().await.expect("alice contacts");
    assert!(alice_contacts.iter().any(|c| c.user_id == "bob"), "bob auto-discovered by alice");
    let bob_contacts = bob.list_contacts_refreshed().await.expect("bob contacts");
    assert!(bob_contacts.iter().any(|c| c.user_id == "alice"), "alice auto-discovered by bob");

    // Alice assigns herself to a group; Bob sees Alice's self-chosen group.
    alice
        .save_contact_groups(vec![ipc::ContactGroup {
            group_id: "研发组".into(),
            name: "研发组".into(),
            member_ids: vec!["alice".into()],
        }])
        .await
        .expect("alice sets own group");
    let started = Instant::now();
    let mut bob_sees_group = false;
    while started.elapsed() < Duration::from_secs(8) {
        let groups = bob.contact_groups();
        if groups.groups.iter().any(|g| {
            g.name == "研发组" && g.member_ids.iter().any(|m| m == "alice")
        }) {
            bob_sees_group = true;
            break;
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    assert!(bob_sees_group, "bob should see alice's self-chosen group");

    // Bob tries to move Alice into another group: the core must ignore it.
    let _ = bob
        .save_contact_groups(vec![ipc::ContactGroup {
            group_id: "篡改组".into(),
            name: "篡改组".into(),
            member_ids: vec!["alice".into()],
        }])
        .await;
    tokio::time::sleep(Duration::from_millis(400)).await;
    let alice_groups = alice.contact_groups();
    assert!(
        alice_groups
            .groups
            .iter()
            .any(|g| g.name == "研发组" && g.member_ids.iter().any(|m| m == "alice")),
        "alice's group must stay unchanged"
    );
    assert!(
        alice_groups.groups.iter().all(|g| g.name != "篡改组"),
        "others must not be able to change alice's group"
    );

    // Direct messaging works without any manual contact add beforehand.
    let marker = "AUTO-DISCOVERY 1a2b 直接发送";
    alice
        .send_text(&send_text("direct:bob", marker))
        .await
        .expect("send without manual add_contact");
    wait_for_text(&bob, "direct:alice", marker, Duration::from_secs(10))
        .await
        .expect("bob receives message from auto-discovered contact");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn offline_member_catches_up_group_epoch_and_receives_messages() {
    let tmp = tempfile::tempdir().unwrap();
    let (_relay, alice, bob) = setup_pair(tmp.path()).await;

    let group = alice
        .create_group("离线同步群", &["bob".to_string()])
        .await
        .expect("create group");
    let gid = group.group_id.clone();
    let conv = format!("group:{gid}");
    assert!(
        wait_for_group(&bob, &gid, Duration::from_secs(8)).await,
        "bob should learn the new group"
    );

    bob.logout().await;
    tokio::time::sleep(Duration::from_millis(400)).await;

    // Epoch advances while bob is offline.
    let updated = alice
        .update_group(&gid, None, Some("离线期间的新公告"), None)
        .await
        .expect("update group announcement");
    assert_eq!(updated.epoch, 2);
    tokio::time::sleep(Duration::from_millis(400)).await;

    bob.login("bob", "bob-pass").await.expect("bob relogin");
    wait_online(&bob, Duration::from_secs(10)).await;

    let started = Instant::now();
    let mut synced = false;
    while started.elapsed() < Duration::from_secs(10) {
        if let Some(g) = bob
            .list_groups()
            .unwrap()
            .into_iter()
            .find(|g| g.group_id == gid)
        {
            if g.epoch == 2 && g.announcement == "离线期间的新公告" {
                synced = true;
                break;
            }
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    assert!(synced, "bob did not catch up to the newer group epoch");

    let marker = "GROUP-OFFLINE-SYNC 离线同步后消息";
    alice
        .send_text(&send_text(&conv, marker))
        .await
        .expect("send group message after epoch change");
    wait_for_text(&bob, &conv, marker, Duration::from_secs(10))
        .await
        .expect("bob must decrypt new-epoch group message after catching up");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn dissolved_group_is_removed_everywhere_and_stays_gone() {
    let tmp = tempfile::tempdir().unwrap();
    let (_relay, alice, bob) = setup_pair(tmp.path()).await;

    let group = alice
        .create_group("待解散群", &["bob".to_string()])
        .await
        .expect("create group");
    let gid = group.group_id.clone();
    assert!(
        wait_for_group(&bob, &gid, Duration::from_secs(8)).await,
        "bob should learn the new group"
    );

    let err = alice
        .group_member_op(&gid, "leave", &[])
        .await
        .expect_err("owner leaving must be rejected");
    assert!(err.to_string().contains("解散"), "unexpected error: {err}");

    alice
        .group_member_op(&gid, "dissolve", &[])
        .await
        .expect("dissolve group");
    assert!(
        alice.list_groups().unwrap().is_empty(),
        "owner should no longer list the dissolved group"
    );

    let started = Instant::now();
    let mut bob_removed = false;
    while started.elapsed() < Duration::from_secs(10) {
        if bob.list_groups().unwrap().is_empty() {
            bob_removed = true;
            break;
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    assert!(bob_removed, "member should learn about group dissolution");

    bob.logout().await;
    tokio::time::sleep(Duration::from_millis(400)).await;
    bob.login("bob", "bob-pass").await.expect("bob relogin");
    wait_online(&bob, Duration::from_secs(10)).await;
    tokio::time::sleep(Duration::from_millis(600)).await;
    assert!(
        bob.list_groups().unwrap().is_empty(),
        "dissolved group must not resurrect after reconnect"
    );

    alice.logout().await;
    tokio::time::sleep(Duration::from_millis(400)).await;
    alice
        .login("alice", "alice-pass")
        .await
        .expect("alice relogin");
    wait_online(&alice, Duration::from_secs(10)).await;
    tokio::time::sleep(Duration::from_millis(600)).await;
    assert!(
        alice.list_groups().unwrap().is_empty(),
        "dissolved group must not resurrect for the owner"
    );
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn removed_offline_member_receives_removal_notice_on_login() {
    let tmp = tempfile::tempdir().unwrap();
    let (_relay, alice, bob) = setup_pair(tmp.path()).await;

    let group = alice
        .create_group("离线踢人群", &["bob".to_string()])
        .await
        .expect("create group");
    let gid = group.group_id.clone();
    assert!(
        wait_for_group(&bob, &gid, Duration::from_secs(8)).await,
        "bob should learn the new group"
    );

    bob.logout().await;
    tokio::time::sleep(Duration::from_millis(400)).await;
    alice
        .group_member_op(&gid, "remove", &["bob".to_string()])
        .await
        .expect("remove bob while offline");
    tokio::time::sleep(Duration::from_millis(300)).await;

    bob.login("bob", "bob-pass").await.expect("bob relogin");
    wait_online(&bob, Duration::from_secs(10)).await;

    let started = Instant::now();
    let mut removed = false;
    while started.elapsed() < Duration::from_secs(10) {
        if bob.list_groups().unwrap().is_empty() {
            removed = true;
            break;
        }
        tokio::time::sleep(Duration::from_millis(150)).await;
    }
    assert!(
        removed,
        "offline removed member should learn about the removal after login"
    );

    bob.logout().await;
    tokio::time::sleep(Duration::from_millis(400)).await;
    bob.login("bob", "bob-pass").await.expect("bob relogin");
    wait_online(&bob, Duration::from_secs(10)).await;
    tokio::time::sleep(Duration::from_millis(500)).await;
    assert!(
        bob.list_groups().unwrap().is_empty(),
        "removal must persist across reconnects"
    );
}
