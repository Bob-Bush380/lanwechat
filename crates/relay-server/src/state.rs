use std::collections::HashMap;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::{SystemTime, UNIX_EPOCH};

use shared_proto::relay::ServerEnvelope;
use tokio::sync::{mpsc, RwLock};

use crate::config::ServerConfig;
use crate::db::{BlobRecord, RelayDb};

pub struct AppState {
    pub cfg: ServerConfig,
    pub db: RelayDb,
    pub cert_fingerprint: String,
    pub blob_dir: PathBuf,
    /// Online users: user_id -> sender channel for real-time ServerEnvelope push
    pub online: RwLock<HashMap<String, mpsc::Sender<ServerEnvelope>>>,
    /// Serializes backup version allocation, file writes and pruning.
    pub backup_lock: tokio::sync::Mutex<()>,
    /// Serializes quota accounting checks with new blob allocation.
    pub quota_lock: Mutex<()>,
    /// In-flight blob operations (streaming downloads, chunk writes, merges).
    /// Cleanup only removes ciphertext when the active count for a blob is 0.
    pub blob_active: Mutex<HashMap<String, usize>>,
}

pub fn now_secs() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0)
}

#[derive(Debug)]
pub enum BlobAccessError {
    NotFound,
    Expired,
    NotReady,
    Db(String),
}

/// Keeps a blob's ciphertext alive while an HTTP response body is streaming or
/// an upload/chunk write is in progress. Dropping it lets the janitor proceed.
pub struct BlobAccessGuard {
    state: Arc<AppState>,
    blob_id: String,
}

impl Drop for BlobAccessGuard {
    fn drop(&mut self) {
        let mut active = self.state.blob_active.lock().unwrap();
        if let Some(count) = active.get_mut(&self.blob_id) {
            if *count <= 1 {
                active.remove(&self.blob_id);
            } else {
                *count -= 1;
            }
        }
    }
}

impl AppState {
    pub fn new(cfg: ServerConfig, db: RelayDb, cert_fingerprint: String) -> anyhow::Result<Arc<Self>> {
        let blob_dir = cfg.data_dir.join("blobs");
        std::fs::create_dir_all(&blob_dir)?;
        Ok(Arc::new(Self {
            cfg,
            db,
            cert_fingerprint,
            blob_dir,
            online: RwLock::new(HashMap::new()),
            backup_lock: tokio::sync::Mutex::new(()),
            quota_lock: Mutex::new(()),
            blob_active: Mutex::new(HashMap::new()),
        }))
    }

    /// Atomically checks blob eligibility (existence, TTL expiry, deletion
    /// flag and, when required, upload completion) and registers an active
    /// operation. The cleanup task acquires the same map before deleting on
    /// disk, so an expired blob is never removed underneath an active stream
    /// and no new request can start once `deleting` is set.
    pub fn acquire_blob_access(
        self: &Arc<Self>,
        blob_id: &str,
        require_completed: bool,
    ) -> Result<(BlobRecord, BlobAccessGuard), BlobAccessError> {
        let mut active = self.blob_active.lock().unwrap();
        let rec = self
            .db
            .get_blob(blob_id)
            .map_err(|e| BlobAccessError::Db(e.to_string()))?
            .ok_or(BlobAccessError::NotFound)?;
        if rec.deleting || rec.expires_at <= now_secs() {
            return Err(BlobAccessError::Expired);
        }
        if require_completed && !rec.completed {
            return Err(BlobAccessError::NotReady);
        }
        *active.entry(blob_id.to_string()).or_insert(0) += 1;
        Ok((
            rec,
            BlobAccessGuard {
                state: self.clone(),
                blob_id: blob_id.to_string(),
            },
        ))
    }
}
