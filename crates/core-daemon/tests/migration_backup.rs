//! Integration tests for encrypted cross-device migration backups.
//!
//! Covers: offline password restore of history + offline ciphertext decryption,
//! wrong password / tampered / incompatible version / empty backup failures,
//! legacy v1 `.lanwx` compatibility, server upload/download auth, duplicate
//! upload idempotency, overwrite versioning, recovery-key download auth and
//! relay ciphertext blindness.

use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};

use core_daemon::app_core::AppCore;
use core_daemon::migration_backup::{
    build_migration_package, MigrationBackupEnvelope, MigrationPayload, MIGRATION_FORMAT,
    MIGRATION_KIND, MIGRATION_VERSION,
};
use crypto_e2ee::backup::{recovery_key_from_password, SALT_LEN as BACKUP_SALT_LEN};
use crypto_e2ee::identity::{IdentityKeyPair, OneTimePreKey, SignedPreKey};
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

fn sample_payload(identity: IdentityKeyPair) -> MigrationPayload {
    let spk = SignedPreKey::generate(1, &identity);
    let opks = vec![OneTimePreKey::generate(1)];
    MigrationPayload {
        format: MIGRATION_FORMAT.into(),
        v: MIGRATION_VERSION,
        user_id: "alice".into(),
        nickname: "SECRET-NICKNAME-9f3a".into(),
        avatar: String::new(),
        exported_at_ms: 1_700_000_000_000,
        identity,
        spk,
        opks,
        vault_key_hex: hex::encode([0x42u8; 32]),
        ratchet_sessions: vec![],
        group_states: vec![],
        my_sender_keys: vec![],
        peer_sender_keys: vec![],
        contacts: vec![],
        profiles: vec![],
        conversations: vec![],
        messages: vec![],
        attachments: vec![],
        group_prefs: vec![],
        left_groups: vec![],
    }
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn offline_restore_recovers_history_and_decrypts_queued_ciphertext() {
    let tmp = tempfile::tempdir().unwrap();
    let relay = boot_relay(tmp.path()).await;
    let alice = new_core(&tmp.path().join("alice"));
    let bob = new_core(&tmp.path().join("bob"));
    alice
        .register_account("alice", "Alice", &relay.addr, &relay.fingerprint, "alice-pass")
        .await
        .unwrap();
    bob.register_account("bob", "Bob", &relay.addr, &relay.fingerprint, "bob-pass")
        .await
        .unwrap();
    wait_online(&alice, Duration::from_secs(10)).await;
    wait_online(&bob, Duration::from_secs(10)).await;
    alice.add_contact("bob", "Bob").await.unwrap();
    bob.add_contact("alice", "Alice").await.unwrap();

    let history = "IT-HISTORY-BEFORE-BACKUP 4c1d";
    alice.send_text(&send_text("direct:bob", history)).await.unwrap();
    let got = wait_for_text(&bob, "direct:alice", history, Duration::from_secs(10))
        .await
        .expect("bob receives history message");
    assert_eq!(got.sender_id, "alice");

    // Bob goes offline and exports a full migration backup.
    bob.logout().await;
    tokio::time::sleep(Duration::from_millis(400)).await;
    let backup_path = tmp.path().join("bob-full.lanwx");
    bob.export_migration_backup("bob-backup-pass-123", backup_path.to_str().unwrap())
        .unwrap();

    // New message encrypted while Bob is offline and queued by the relay.
    let queued = "IT-QUEUED-AFTER-BACKUP 9e72";
    alice.send_text(&send_text("direct:bob", queued)).await.unwrap();
    tokio::time::sleep(Duration::from_millis(700)).await;

    // Fresh device: wrong password must fail without creating an account.
    let bob2 = new_core(&tmp.path().join("bob-new-device"));
    let err = bob2
        .import_backup(backup_path.to_str().unwrap(), "wrong-backup-pass")
        .await
        .unwrap_err();
    assert!(err.to_string().contains("密码错误") || err.to_string().contains("篡改"));
    assert!(bob2.account_summary().is_none());

    // Correct password restores keys and local history snapshot.
    bob2.import_backup(backup_path.to_str().unwrap(), "bob-backup-pass-123")
        .await
        .unwrap();
    assert_eq!(bob2.account_summary().unwrap().0, "bob");
    let (restored_msgs, _) = bob2.list_messages("direct:alice", 0, 200).unwrap();
    assert!(
        restored_msgs.iter().any(|m| m.text == history),
        "restored device should see historical message"
    );

    // Login with the restored identity decrypts the ciphertext queued on the
    // relay after the backup was taken (uses restored Double Ratchet state).
    bob2.set_server_auto(&relay.addr, &relay.fingerprint)
        .await
        .unwrap();
    bob2.login("bob", "bob-pass").await.unwrap();
    wait_online(&bob2, Duration::from_secs(10)).await;
    let decrypted = wait_for_text(&bob2, "direct:alice", queued, Duration::from_secs(15))
        .await
        .expect("restored ratchet state should decrypt queued historical ciphertext");
    assert_eq!(decrypted.sender_id, "alice");

    // Relay-side independence: queued plaintext must never appear in relay data.
    assert!(scan_for_plaintext(&relay.data_dir, queued.as_bytes()).is_empty());
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn backup_failure_modes_and_legacy_v1_compatibility() {
    let tmp = tempfile::tempdir().unwrap();
    let relay = boot_relay(tmp.path()).await;
    let alice = new_core(&tmp.path().join("alice"));
    alice
        .register_account("alice", "Alice", &relay.addr, &relay.fingerprint, "alice-pass")
        .await
        .unwrap();
    wait_online(&alice, Duration::from_secs(10)).await;

    let path = tmp.path().join("alice-full.lanwx");
    alice
        .export_migration_backup("alice-backup-pass-123", path.to_str().unwrap())
        .unwrap();
    let raw = std::fs::read(&path).unwrap();

    // Empty backup.
    let empty_path = tmp.path().join("empty.lanwx");
    std::fs::write(&empty_path, b"").unwrap();
    let fresh = new_core(&tmp.path().join("fresh-empty"));
    assert!(fresh
        .import_backup(empty_path.to_str().unwrap(), "alice-backup-pass-123")
        .await
        .is_err());

    // Tampered ciphertext (checksum/ AEAD must reject).
    let mut env: MigrationBackupEnvelope = serde_json::from_slice(&raw).unwrap();
    let mut ct = hex::decode(&env.ciphertext_hex).unwrap();
    ct[0] ^= 0x7f;
    env.ciphertext_hex = hex::encode(ct);
    let tampered_path = tmp.path().join("tampered.lanwx");
    std::fs::write(&tampered_path, serde_json::to_vec(&env).unwrap()).unwrap();
    let fresh = new_core(&tmp.path().join("fresh-tampered"));
    let err = fresh
        .import_backup(tampered_path.to_str().unwrap(), "alice-backup-pass-123")
        .await
        .unwrap_err();
    assert!(
        err.to_string().contains("完整性") || err.to_string().contains("篡改"),
        "unexpected error: {err}"
    );

    // Incompatible version.
    let mut env: MigrationBackupEnvelope = serde_json::from_slice(&raw).unwrap();
    env.v = 99;
    env.format = MIGRATION_FORMAT.into();
    env.kind = MIGRATION_KIND.into();
    let version_path = tmp.path().join("future.lanwx");
    std::fs::write(&version_path, serde_json::to_vec(&env).unwrap()).unwrap();
    let fresh = new_core(&tmp.path().join("fresh-version"));
    let err = fresh
        .import_backup(version_path.to_str().unwrap(), "alice-backup-pass-123")
        .await
        .unwrap_err();
    assert!(err.to_string().contains("版本不兼容"), "unexpected error: {err}");

    // Legacy v1 identity backup remains importable.
    let legacy_path = tmp.path().join("alice-identity.lanwx");
    alice
        .export_backup("legacy-pass-123", legacy_path.to_str().unwrap())
        .unwrap();
    let fresh_legacy = new_core(&tmp.path().join("fresh-legacy"));
    fresh_legacy
        .import_backup(legacy_path.to_str().unwrap(), "legacy-pass-123")
        .await
        .unwrap();
    assert_eq!(fresh_legacy.account_summary().unwrap().0, "alice");

    // Same user_id with a different identity key must be rejected to protect
    // the existing local identity key (existing data stays untouched).
    let other_payload = sample_payload(IdentityKeyPair::generate());
    let other_pkg = build_migration_package("other-backup-pass-123", &other_payload).unwrap();
    let other_path = tmp.path().join("conflict.lanwx");
    std::fs::write(&other_path, &other_pkg.bytes).unwrap();
    let err = fresh_legacy
        .import_backup(other_path.to_str().unwrap(), "other-backup-pass-123")
        .await
        .unwrap_err();
    assert!(
        err.to_string().contains("身份密钥与备份不一致"),
        "unexpected conflict error: {err}"
    );
    assert_eq!(fresh_legacy.account_summary().unwrap().0, "alice");

    // Server-backed restore: upload encrypted backup, reject missing account
    // and wrong backup password, then restore on a fresh device core.
    alice
        .upload_migration_backup("alice-backup-pass-123", true)
        .await
        .unwrap();
    let fresh_server = new_core(&tmp.path().join("fresh-server"));
    let err = fresh_server
        .restore_migration_backup_from_server(
            "alice",
            "wrong-backup-pass",
            &relay.addr,
            &relay.fingerprint,
        )
        .await
        .unwrap_err();
    assert!(err.to_string().contains("密码错误"), "unexpected error: {err}");

    let wrong_user = fresh_server
        .restore_migration_backup_from_server(
            "no-such-user",
            "alice-backup-pass-123",
            &relay.addr,
            &relay.fingerprint,
        )
        .await
        .unwrap_err();
    assert!(
        wrong_user.to_string().contains("不存在"),
        "unexpected missing-backup error: {wrong_user}"
    );

    fresh_server
        .restore_migration_backup_from_server(
            "alice",
            "alice-backup-pass-123",
            &relay.addr,
            &relay.fingerprint,
        )
        .await
        .unwrap();
    assert_eq!(fresh_server.account_summary().unwrap().0, "alice");
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn server_backup_upload_download_auth_versions_and_blindness() {
    let tmp = tempfile::tempdir().unwrap();
    let relay = boot_relay(tmp.path()).await;

    let identity = IdentityKeyPair::generate();
    let spk = SignedPreKey::generate(1, &identity);
    let opks: Vec<OneTimePreKey> = vec![OneTimePreKey::generate(1)];
    let tls_cfg = core_daemon::net_client::build_pinned_tls_config(relay.fingerprint.clone());
    core_daemon::net_client::register_http(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        "Alice",
        "",
        &identity,
        &spk,
        &opks,
    )
    .await
    .unwrap();

    let passphrase = "backup-pass-12345";
    let payload1 = sample_payload(identity.clone());
    let pkg1 = build_migration_package(passphrase, &payload1).unwrap();
    // Empty package is rejected before/at the HTTP layer.
    assert!(core_daemon::net_client::upload_migration_backup(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &identity,
        &[],
        &pkg1.recovery_pub_hex,
        &pkg1.salt_hex,
        pkg1.kdf_iterations,
        &pkg1.kdf_algorithm,
        false,
    )
    .await
    .is_err());

    // First upload.
    let up1 = core_daemon::net_client::upload_migration_backup(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &identity,
        &pkg1.bytes,
        &pkg1.recovery_pub_hex,
        &pkg1.salt_hex,
        pkg1.kdf_iterations,
        &pkg1.kdf_algorithm,
        false,
    )
    .await
    .unwrap();
    assert_eq!(up1.version, 1);
    assert!(!up1.duplicate);

    // Same bytes again: idempotent duplicate, version unchanged.
    let dup = core_daemon::net_client::upload_migration_backup(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &identity,
        &pkg1.bytes,
        &pkg1.recovery_pub_hex,
        &pkg1.salt_hex,
        pkg1.kdf_iterations,
        &pkg1.kdf_algorithm,
        false,
    )
    .await
    .unwrap();
    assert_eq!(dup.version, 1);
    assert!(dup.duplicate);

    // Different package without overwrite: conflict.
    let mut payload2 = sample_payload(identity.clone());
    payload2.exported_at_ms += 1_000;
    let pkg2 = build_migration_package(passphrase, &payload2).unwrap();
    let conflict = core_daemon::net_client::upload_migration_backup(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &identity,
        &pkg2.bytes,
        &pkg2.recovery_pub_hex,
        &pkg2.salt_hex,
        pkg2.kdf_iterations,
        &pkg2.kdf_algorithm,
        false,
    )
    .await
    .unwrap_err();
    assert!(conflict.to_string().contains("409"), "error: {conflict}");

    // Explicit overwrite allocates a new version.
    let up2 = core_daemon::net_client::upload_migration_backup(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &identity,
        &pkg2.bytes,
        &pkg2.recovery_pub_hex,
        &pkg2.salt_hex,
        pkg2.kdf_iterations,
        &pkg2.kdf_algorithm,
        true,
    )
    .await
    .unwrap();
    assert_eq!(up2.version, 2);
    assert!(!up2.duplicate);

    let meta = core_daemon::net_client::fetch_backup_meta(&relay.addr, tls_cfg.clone(), "alice")
        .await
        .unwrap();
    assert!(meta.exists);
    assert_eq!(meta.version, 2);
    assert_eq!(meta.sha256, up2.sha256);

    // Authenticated identity download returns the latest encrypted package.
    let dl = core_daemon::net_client::download_migration_backup_identity(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &identity,
        None,
    )
    .await
    .unwrap();
    assert_eq!(dl.bytes, pkg2.bytes);

    // Another identity cannot download Alice's backup.
    let attacker = IdentityKeyPair::generate();
    assert!(core_daemon::net_client::download_migration_backup_identity(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &attacker,
        None,
    )
    .await
    .is_err());

    // Recovery auth: correct backup password derives key accepted by relay;
    // wrong backup password is rejected.
    let env: MigrationBackupEnvelope = serde_json::from_slice(&pkg2.bytes).unwrap();
    let salt = hex::decode(&env.kdf.salt_hex).unwrap();
    assert_eq!(salt.len(), BACKUP_SALT_LEN);
    let recovery_key =
        recovery_key_from_password(passphrase, &salt, env.kdf.iterations).unwrap();
    let dl_recovery = core_daemon::net_client::download_migration_backup_recovery(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &recovery_key,
        None,
    )
    .await
    .unwrap();
    assert_eq!(dl_recovery.bytes, pkg2.bytes);
    let wrong_key = recovery_key_from_password("wrong-pass-12345", &salt, env.kdf.iterations).unwrap();
    assert!(core_daemon::net_client::download_migration_backup_recovery(
        &relay.addr,
        tls_cfg.clone(),
        "alice",
        &wrong_key,
        None,
    )
    .await
    .is_err());

    // Missing backup on server gives an explicit 404.
    assert!(core_daemon::net_client::fetch_backup_meta(&relay.addr, tls_cfg.clone(), "nobody")
        .await
        .unwrap()
        .exists
        == false);

    // Relay stores only ciphertext: plaintext nickname/password never hit disk.
    assert!(scan_for_plaintext(&relay.data_dir, b"SECRET-NICKNAME-9f3a").is_empty());
    assert!(scan_for_plaintext(&relay.data_dir, passphrase.as_bytes()).is_empty());
    assert!(relay.data_dir.join("backups").is_dir());
}
