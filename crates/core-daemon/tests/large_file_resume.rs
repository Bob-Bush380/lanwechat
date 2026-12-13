//! Soak test: large attachment (128 MiB) pauses mid-upload, persists its
//! chunk bitmap, resumes from that bitmap, then verifies the receiver's
//! decrypted file and SHA-256 digest. Marked `#[ignore]` because it writes
//! hundreds of MiB; run explicitly:
//!
//! ```text
//! cargo test -p core-daemon --offline --test large_file_resume -- --ignored --nocapture
//! ```

use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, Instant};

use core_daemon::app_core::AppCore;
use core_daemon::attachments;
use relay_server::config::{DirectoryMode, ServerConfig};
use relay_server::start_relay_server;
use shared_proto::ipc;
use tokio::sync::broadcast;

struct TestRelay {
    addr: String,
    fingerprint: String,
    handle: tokio::task::JoinHandle<()>,
}

impl Drop for TestRelay {
    fn drop(&mut self) {
        self.handle.abort();
    }
}

async fn boot_relay(root: &Path) -> TestRelay {
    let cfg = ServerConfig {
        bind_addr: "127.0.0.1:0".parse().unwrap(),
        data_dir: root.join("relay"),
        directory_mode: DirectoryMode::LanVisible,
        enable_mdns: false,
        server_name: "large-file-relay".into(),
        ..ServerConfig::default()
    };
    let running = start_relay_server(cfg).await.expect("relay start");
    TestRelay {
        addr: format!("127.0.0.1:{}", running.local_addr.port()),
        fingerprint: running.cert_fingerprint,
        handle: running.handle,
    }
}

fn new_core(dir: &Path) -> Arc<AppCore> {
    let (tx, _rx) = broadcast::channel(8192);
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

async fn setup_pair(root: &Path) -> (TestRelay, Arc<AppCore>, Arc<AppCore>) {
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
    alice.add_contact("bob", "Bob").await.expect("add bob");
    bob.add_contact("alice", "Alice").await.expect("add alice");
    (relay, alice, bob)
}

fn find_attachment(core: &Arc<AppCore>, conv: &str, aid: &str) -> Option<ipc::Attachment> {
    core.list_attachments(conv)
        .ok()?
        .into_iter()
        .find(|a| a.attachment_id == aid)
}

#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
#[ignore = "writes ~128 MiB and takes several minutes"]
async fn large_file_pause_resume_and_sha256() {
    let tmp = tempfile::tempdir().unwrap();
    let (relay, alice, bob) = setup_pair(tmp.path()).await;

    const SIZE: usize = 128 * 1024 * 1024;
    const CANARY: &[u8] = b"LARGE-FILE-CANARY-4d91";
    let src = tmp.path().join("large-payload.bin");
    {
        use std::io::Write;
        let mut f = std::fs::File::create(&src).unwrap();
        let chunk = vec![0x5Au8; 1024 * 1024];
        for _ in 0..SIZE / chunk.len() {
            f.write_all(&chunk).unwrap();
        }
    }
    {
        use std::io::{Seek, SeekFrom, Write};
        let mut f = std::fs::OpenOptions::new().write(true).open(&src).unwrap();
        f.seek(SeekFrom::Start(0)).unwrap();
        f.write_all(CANARY).unwrap();
    }
    let src_sha = attachments::sha256_file(&src).unwrap();

    let sent = alice
        .send_attachment(&ipc::SendAttachment {
            conv_id: "direct:bob".into(),
            path: src.to_string_lossy().into_owned(),
            kind: "file".into(),
            caption: "128MiB 断点续传".into(),
            thumb_path: String::new(),
            width: 0,
            height: 0,
        })
        .await
        .expect("send attachment");
    let aid = alice
        .list_attachments("direct:bob")
        .expect("list attachments")
        .into_iter()
        .find(|a| a.msg_uuid == sent.msg_uuid)
        .map(|a| a.attachment_id)
        .expect("attachment id in send result");

    // Wait until several chunks are committed, then pause.
    let pause_at: u64 = 8 * 1024 * 1024;
    let started = Instant::now();
    let mut paused = false;
    while started.elapsed() < Duration::from_secs(60) {
        if let Some(a) = find_attachment(&alice, "direct:bob", &aid) {
            if a.transfer_state == "Completed" {
                panic!("upload finished before it could be paused");
            }
            if a.transferred_bytes >= pause_at && a.transfer_state == "Active" {
                alice.attachment_action(&aid, "pause").await.expect("pause");
                paused = true;
                break;
            }
        }
        tokio::time::sleep(Duration::from_millis(10)).await;
    }
    assert!(paused, "did not observe an active transfer to pause");

    let paused_record = loop {
        if let Some(a) = find_attachment(&alice, "direct:bob", &aid) {
            if a.transfer_state == "Paused" {
                break a;
            }
        }
        assert!(
            started.elapsed() < Duration::from_secs(60),
            "upload did not settle into Paused"
        );
        tokio::time::sleep(Duration::from_millis(50)).await;
    };
    assert!(
        paused_record.transferred_bytes >= pause_at,
        "paused below requested offset: {}",
        paused_record.transferred_bytes
    );
    assert!(
        paused_record.transferred_bytes < SIZE as u64,
        "paused record unexpectedly complete"
    );
    eprintln!(
        "paused at {} / {} bytes",
        paused_record.transferred_bytes, paused_record.total_bytes
    );

    alice
        .attachment_action(&aid, "resume")
        .await
        .expect("resume upload");

    let started = Instant::now();
    let uploaded = loop {
        if let Some(a) = find_attachment(&alice, "direct:bob", &aid) {
            if a.transfer_state == "Completed" {
                break a;
            }
            if a.transfer_state == "Failed" {
                panic!("upload failed: {}", a.error);
            }
        }
        assert!(
            started.elapsed() < Duration::from_secs(300),
            "upload did not complete after resume"
        );
        tokio::time::sleep(Duration::from_millis(100)).await;
    };
    assert_eq!(uploaded.transferred_bytes, SIZE as u64);

    let started = Instant::now();
    let downloaded = loop {
        if let Some(a) = find_attachment(&bob, "direct:alice", &aid) {
            if a.transfer_state == "Completed" {
                break a;
            }
            if a.transfer_state == "Failed" {
                panic!("download failed: {}", a.error);
            }
        }
        assert!(
            started.elapsed() < Duration::from_secs(300),
            "download did not complete"
        );
        tokio::time::sleep(Duration::from_millis(100)).await;
    };
    let local = PathBuf::from(&downloaded.local_path);
    assert!(local.is_file(), "downloaded file missing");
    assert_eq!(
        std::fs::metadata(&local).unwrap().len(),
        SIZE as u64,
        "downloaded size mismatch"
    );
    let got_sha = attachments::sha256_file(&local).unwrap();
    assert_eq!(got_sha, src_sha, "SHA-256 mismatch after resume");

    // The relay must still be blind: a canary in the file is not on disk.
    let hits = {
        let mut hits = Vec::new();
        let mut stack = vec![tmp.path().join("relay")];
        while let Some(p) = stack.pop() {
            let Ok(meta) = std::fs::metadata(&p) else { continue };
            if meta.is_dir() {
                if let Ok(rd) = std::fs::read_dir(&p) {
                    for e in rd.flatten() {
                        stack.push(e.path());
                    }
                }
            } else if let Ok(bytes) = std::fs::read(&p) {
                if bytes.windows(CANARY.len()).any(|w| w == CANARY) {
                    hits.push(p);
                }
            }
        }
        hits
    };
    assert!(hits.is_empty(), "plaintext leaked to relay: {hits:?}");
    let _ = relay;
}
