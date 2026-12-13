use std::collections::HashMap;
use std::path::PathBuf;
use std::sync::Arc;

use shared_proto::relay::ServerEnvelope;
use tokio::sync::{mpsc, RwLock};

use crate::config::ServerConfig;
use crate::db::RelayDb;

pub struct AppState {
    pub cfg: ServerConfig,
    pub db: RelayDb,
    pub cert_fingerprint: String,
    pub blob_dir: PathBuf,
    /// Online users: user_id -> sender channel for real-time ServerEnvelope push
    pub online: RwLock<HashMap<String, mpsc::Sender<ServerEnvelope>>>,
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
        }))
    }
}
