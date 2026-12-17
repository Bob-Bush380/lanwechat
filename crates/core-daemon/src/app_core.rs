use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, RwLock};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use anyhow::Context;
use crypto_e2ee::chunk_aead::FileCryptoHeader;
use crypto_e2ee::double_ratchet::DoubleRatchetSession;
use crypto_e2ee::identity::{
    compute_safety_number, verify_identity_signature, IdentityKeyPair, OneTimePreKey, PreKeyBundle,
    SignedPreKey,
};
use crypto_e2ee::sender_keys::{
    GroupMemberEntry, GroupRole, GroupState, SenderKeyRecord, SenderKeyState,
};
use crypto_e2ee::x3dh;
use prost::Message as ProstMessage;
use rand::rngs::OsRng;
use rand::RngCore;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use shared_proto::ipc;
use shared_proto::relay::{
    server_envelope, DeliverCipherMessage, DeliveryAck, DissolveGroupReq, GroupDissolved,
    GroupStateFetchReq, GroupStateSync, ListGroupsReq, PreKeyFetchReq, PreKeyUpload,
    PresenceQueryReq, PresenceQueryResp, SendCipherMessage, ServerEnvelope, TargetType,
};
use tokio::sync::{broadcast, Mutex as AsyncMutex};
use tracing::warn;
use uuid::Uuid;

use crate::attachments::{
    self, bitmap_len, chunk_count, recommended_chunk_size, DownloadOutcome, TransferDecision,
    UploadOutcome, UPLOAD_CHUNK_SIZE,
};
use crate::local_db::{
    AttachmentRecord, ContactRecord, ConversationRecord, GroupPrefs, LocalDb, StoredMessage,
    VaultKey,
};
use crate::migration_backup::{
    build_migration_package, open_migration_package, MigrationPayload, ProfileSnapshotEntry,
    GroupPrefsSnapshotEntry, RatchetSnapshotEntry, BACKUP_KDF_ALGORITHM, MIGRATION_FORMAT,
    MIGRATION_KIND,
};
use crate::net_client::{self, build_pinned_tls_config, HttpsClient, NetEvent, NetHandle};use crate::vault;
use crate::wire::{
    AttachmentDescriptor, ContentPayload, DirectWire, GroupWire, PreKeyHeader,
};

const PAGE_SIZE: usize = 40;

#[derive(Clone)]
pub struct Account {
    pub user_id: String,
    pub nickname: String,
    pub avatar: String,
    pub identity: IdentityKeyPair,
    pub spk: SignedPreKey,
    pub opks: Vec<OneTimePreKey>,
}

#[derive(Clone, Debug)]
pub struct SettingsData {
    pub theme: String,
    pub enter_sends: bool,
    pub close_to_tray: bool,
    pub notifications: bool,
    pub server_addr: String,
    pub server_fingerprint: String,
}

/// Serialized form of a group delivery that arrived before the sender's key
/// distribution. Stored in `pending_group_inbox` and replayed verbatim.
#[derive(Clone, Debug, Serialize, Deserialize)]
struct PendingGroupDelivery {
    offline_id: u64,
    msg_uuid: String,
    target_type: i32,
    sender_id: String,
    target_id: String,
    group_epoch: u64,
    ciphertext_payload: Vec<u8>,
    sender_timestamp_ms: i64,
}

impl PendingGroupDelivery {
    fn from_delivery(d: &DeliverCipherMessage) -> Self {
        Self {
            offline_id: d.offline_id,
            msg_uuid: d.msg_uuid.clone(),
            target_type: d.target_type,
            sender_id: d.sender_id.clone(),
            target_id: d.target_id.clone(),
            group_epoch: d.group_epoch,
            ciphertext_payload: d.ciphertext_payload.clone(),
            sender_timestamp_ms: d.sender_timestamp_ms,
        }
    }

    fn into_delivery(self) -> DeliverCipherMessage {
        DeliverCipherMessage {
            offline_id: self.offline_id,
            msg_uuid: self.msg_uuid,
            target_type: self.target_type,
            sender_id: self.sender_id,
            target_id: self.target_id,
            group_epoch: self.group_epoch,
            ciphertext_payload: self.ciphertext_payload,
            sender_timestamp_ms: self.sender_timestamp_ms,
        }
    }
}

impl Default for SettingsData {
    fn default() -> Self {
        Self {
            theme: "light".into(),
            enter_sends: true,
            close_to_tray: true,
            notifications: true,
            server_addr: String::new(),
            server_fingerprint: String::new(),
        }
    }
}

pub struct AppCore {
    pub data_dir: PathBuf,
    account_dir: RwLock<PathBuf>,
    pub db: Mutex<LocalDb>,
    pub vault: RwLock<VaultKey>,
    account: RwLock<Option<Account>>,
    net: AsyncMutex<Option<NetHandle>>,
    pub events: broadcast::Sender<ipc::CoreEvent>,
    connection: RwLock<String>,
    logged_in: AtomicBool,
    settings: RwLock<SettingsData>,
    presence: RwLock<HashMap<String, bool>>,
    transfer_tasks: Mutex<HashMap<String, tokio::task::AbortHandle>>,
    crypto_lock: AsyncMutex<()>,
}

fn sanitize_account_dir(user_id: &str) -> String {
    let cleaned: String = user_id
        .trim()
        .chars()
        .map(|c| {
            if c.is_ascii_alphanumeric() || c == '_' || c == '-' {
                c
            } else {
                '_'
            }
        })
        .collect();
    if cleaned.is_empty() {
        "_pending".to_string()
    } else {
        cleaned
    }
}

fn load_settings_from_db(db: &LocalDb) -> anyhow::Result<SettingsData> {
    let mut settings = SettingsData {
        theme: db.get_setting("theme")?.unwrap_or_else(|| "light".into()),
        enter_sends: db
            .get_setting("enter_sends")?
            .map(|v| v != "0")
            .unwrap_or(true),
        close_to_tray: db
            .get_setting("close_to_tray")?
            .map(|v| v != "0")
            .unwrap_or(true),
        notifications: db
            .get_setting("notifications")?
            .map(|v| v != "0")
            .unwrap_or(true),
        server_addr: db.get_setting("server_addr")?.unwrap_or_default(),
        server_fingerprint: db.get_setting("server_fingerprint")?.unwrap_or_default(),
    };
    if settings.server_addr.is_empty() {
        if let Some(addr) = db.get_setting("relay_addr")? {
            settings.server_addr = addr;
        }
    }
    Ok(settings)
}

fn load_account_from_db(db: &LocalDb) -> anyhow::Result<Option<Account>> {
    let Some((uid, nick, id, spk, opks)) = db.load_identity()? else {
        return Ok(None);
    };
    let avatar = db
        .get_meta("avatar")
        .ok()
        .flatten()
        .or_else(|| db.get_setting("avatar").ok().flatten())
        .unwrap_or_default();
    Ok(Some(Account {
        user_id: uid,
        nickname: nick,
        avatar,
        identity: id,
        spk,
        opks,
    }))
}

fn copy_dir_recursive(src: &Path, dst: &Path) -> anyhow::Result<()> {
    if !src.is_dir() {
        return Ok(());
    }
    std::fs::create_dir_all(dst)?;
    for entry in std::fs::read_dir(src)? {
        let entry = entry?;
        let from = entry.path();
        let to = dst.join(entry.file_name());
        if from.is_dir() {
            copy_dir_recursive(&from, &to)?;
        } else {
            std::fs::copy(&from, &to)
                .with_context(|| format!("copy {} -> {}", from.display(), to.display()))?;
        }
    }
    Ok(())
}

fn move_dir_contents(src: &Path, dst: &Path) -> anyhow::Result<()> {
    if !src.is_dir() {
        return Ok(());
    }
    std::fs::create_dir_all(dst)?;
    for entry in std::fs::read_dir(src)? {
        let entry = entry?;
        let from = entry.path();
        let to = dst.join(entry.file_name());
        if from.is_dir() {
            move_dir_contents(&from, &to)?;
            let _ = std::fs::remove_dir(&from);
        } else if !to.exists() {
            if std::fs::rename(&from, &to).is_err() {
                std::fs::copy(&from, &to)?;
                let _ = std::fs::remove_file(&from);
            }
        }
    }
    let _ = std::fs::remove_dir(src);
    Ok(())
}

fn migrate_legacy_root_layout(base_dir: &Path) -> anyhow::Result<()> {
    let active_file = base_dir.join("active_account");
    let legacy_db = base_dir.join("messages.db");
    if active_file.exists() || !legacy_db.is_file() {
        return Ok(());
    }
    let uid_opt = {
        let v = vault::load_or_create_vault_key(base_dir)?;
        let db = LocalDb::open(&legacy_db, v)?;
        db.load_identity()?.map(|(uid, _, _, _, _)| uid)
    };
    let Some(uid) = uid_opt else {
        return Ok(());
    };
    let safe = sanitize_account_dir(&uid);
    let acct_dir = base_dir.join(&safe);
    let chat_data_dir = acct_dir.join("chat_data");
    let chat_files_dir = acct_dir.join("chat_files");
    std::fs::create_dir_all(&chat_data_dir)?;
    std::fs::create_dir_all(chat_files_dir.join("thumbs"))?;

    for fname in ["vault.key", "messages.db", "messages.db-wal", "messages.db-shm"] {
        let src = base_dir.join(fname);
        let dst = chat_data_dir.join(fname);
        if src.is_file() && !dst.exists() {
            if std::fs::rename(&src, &dst).is_err() {
                std::fs::copy(&src, &dst)?;
                let _ = std::fs::remove_file(&src);
            }
        }
    }
    let _ = move_dir_contents(&base_dir.join("files"), &chat_files_dir);
    let _ = move_dir_contents(&base_dir.join("thumbs"), &chat_files_dir.join("thumbs"));
    let _ = std::fs::write(&active_file, safe);
    Ok(())
}

impl AppCore {
    pub fn new(data_dir: PathBuf, events: broadcast::Sender<ipc::CoreEvent>) -> anyhow::Result<Arc<Self>> {
        std::fs::create_dir_all(&data_dir)?;
        if let Err(e) = migrate_legacy_root_layout(&data_dir) {
            warn!(error = %e, "legacy account layout migration skipped");
        }

        let active_uid = std::fs::read_to_string(data_dir.join("active_account"))
            .ok()
            .map(|s| sanitize_account_dir(&s))
            .filter(|s| {
                !s.is_empty()
                    && s != "_pending"
                    && data_dir.join(s).join("chat_data/messages.db").is_file()
            });

        let account_dir = match active_uid {
            Some(uid) => data_dir.join(uid),
            None => data_dir.join("_pending"),
        };
        let chat_data_dir = account_dir.join("chat_data");
        let chat_files_dir = account_dir.join("chat_files");
        std::fs::create_dir_all(&chat_data_dir)?;
        std::fs::create_dir_all(chat_files_dir.join("thumbs"))?;

        let vault = vault::load_or_create_vault_key(&chat_data_dir)?;
        let db = LocalDb::open(&chat_data_dir.join("messages.db"), vault.clone())?;
        let settings = load_settings_from_db(&db)?;
        let account = load_account_from_db(&db)?;

        Ok(Arc::new(Self {
            data_dir,
            account_dir: RwLock::new(account_dir),
            db: Mutex::new(db),
            vault: RwLock::new(vault),
            account: RwLock::new(account),
            net: AsyncMutex::new(None),
            events,
            connection: RwLock::new("offline".into()),
            logged_in: AtomicBool::new(false),
            settings: RwLock::new(settings),
            presence: RwLock::new(HashMap::new()),
            transfer_tasks: Mutex::new(HashMap::new()),
            crypto_lock: AsyncMutex::new(()),
        }))
    }

    pub fn current_account_dir(&self) -> PathBuf {
        self.account_dir.read().unwrap().clone()
    }

    pub fn chat_files_dir(&self) -> PathBuf {
        self.current_account_dir().join("chat_files")
    }

    // ---- helpers --------------------------------------------------------
    pub fn emit(&self, event: ipc::CoreEvent) {
        let _ = self.events.send(event);
    }

    fn toast(&self, text: impl Into<String>, level: i32) {
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::Toast(ipc::ToastEvent {
                text: text.into(),
                level,
            })),
        });
    }

    pub fn settings_data(&self) -> SettingsData {
        self.settings.read().unwrap().clone()
    }

    pub fn settings_proto(&self) -> ipc::Settings {
        let s = self.settings_data();
        let active_dir = if self.account_summary().is_some() {
            self.current_account_dir()
        } else {
            self.data_dir.clone()
        };
        ipc::Settings {
            theme: s.theme,
            enter_sends: s.enter_sends,
            close_to_tray: s.close_to_tray,
            notifications: s.notifications,
            server_addr: display_addr(&s.server_addr),
            server_fingerprint: s.server_fingerprint,
            data_dir: active_dir.to_string_lossy().into_owned(),
        }
    }

    pub fn account_summary(&self) -> Option<(String, String)> {
        self.account
            .read()
            .unwrap()
            .as_ref()
            .map(|a| (a.user_id.clone(), a.nickname.clone()))
    }

    pub fn is_logged_in(&self) -> bool {
        self.logged_in.load(Ordering::SeqCst)
    }

    pub fn connection_state(&self) -> String {
        self.connection.read().unwrap().clone()
    }

    pub fn app_state_proto(&self) -> ipc::AppState {
        let s = self.settings_data();
        let acc = self.account.read().unwrap().clone();
        ipc::AppState {
            account_exists: acc.is_some(),
            logged_in: self.is_logged_in(),
            user_id: acc.as_ref().map(|a| a.user_id.clone()).unwrap_or_default(),
            nickname: acc.as_ref().map(|a| a.nickname.clone()).unwrap_or_default(),
            server_addr: display_addr(&s.server_addr),
            server_fingerprint: s.server_fingerprint,
            theme: s.theme,
            enter_sends: s.enter_sends,
            connection_state: self.connection_state(),
            password_set: self.password_is_set(),
            avatar: acc.as_ref().map(|a| a.avatar.clone()).unwrap_or_default(),
        }
    }

    fn password_is_set(&self) -> bool {
        self.db
            .lock()
            .unwrap()
            .get_setting("login_password_hash")
            .ok()
            .flatten()
            .is_some_and(|v| !v.is_empty())
    }

    fn require_account(&self) -> anyhow::Result<Account> {
        self.account
            .read()
            .unwrap()
            .clone()
            .ok_or_else(|| anyhow::anyhow!("尚未创建或登录账号"))
    }

    fn set_connection(&self, state: &str, detail: &str) {
        *self.connection.write().unwrap() = state.to_string();
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::Connection(ipc::ConnectionStateEvent {
                state: state.into(),
                detail: detail.into(),
            })),
        });
    }

    async fn net_handle(&self) -> Option<NetHandle> {
        self.net.lock().await.clone()
    }

    fn tls_cfg(&self) -> Arc<rustls::ClientConfig> {
        build_pinned_tls_config(self.settings_data().server_fingerprint)
    }

    fn server_addr(&self) -> anyhow::Result<String> {
        let s = self.settings_data();
        if s.server_addr.is_empty() {
            anyhow::bail!("尚未配置服务器");
        }
        Ok(s.server_addr)
    }

    /// Returns a dialable IPv4 relay address. If the saved address is malformed
    /// or non-IPv4, falls back to fresh LAN mDNS discovery and persists it.
    async fn resolve_usable_server(&self) -> anyhow::Result<String> {
        let stored = self.server_addr()?;
        let normalized = normalize_addr(&stored);
        if server_addr_problem(&normalized).is_none() {
            if normalized != stored {
                let fp = self.settings_data().server_fingerprint;
                self.set_server(&normalized, &fp)?;
            }
            return Ok(normalized);
        }
        tracing::warn!(addr = %stored, "saved relay address is unusable; retrying LAN discovery");
        if let Ok(list) = net_client::discover_lan_servers(Duration::from_millis(1600)).await {
            for s in list {
                let addr = net_client::format_host_port(&s.host, s.port);
                if server_addr_problem(&addr).is_some() {
                    continue;
                }
                let mut fp = s.fp_full;
                if fp.len() != 64 {
                    fp = net_client::probe_server_fingerprint(&addr)
                        .await
                        .unwrap_or_default();
                }
                if fp.len() != 64 {
                    continue;
                }
                self.set_server(&addr, &fp)?;
                tracing::info!(old = %stored, new = %addr, "repaired saved relay address via LAN discovery");
                return Ok(addr);
            }
        }
        anyhow::bail!(
            "服务器地址不可用：{}。请在登录页重新发现或输入局域网 IPv4 服务器地址",
            server_addr_problem(&normalized).unwrap_or_else(|| "格式无效".into())
        )
    }

    // ---- server / account ----------------------------------------------
    pub async fn discover_servers(&self, timeout_ms: u32) -> anyhow::Result<Vec<ipc::ServerInfo>> {
        let timeout = Duration::from_millis(u64::from(timeout_ms.clamp(200, 5000)));
        let list = net_client::discover_lan_servers(timeout).await?;
        let mut out = Vec::new();
        for s in list {
            let mut fp_full = s.fp_full;
            let addr = net_client::format_host_port(&s.host, s.port);
            if fp_full.len() != 64 {
                // Older relays advertise only a 16-char prefix. Probe the
                // certificate once so the client can still auto-pin safely.
                fp_full = net_client::probe_server_fingerprint(&addr)
                    .await
                    .unwrap_or_default();
            }
            let fp_prefix = if fp_full.len() >= 16 {
                fp_full[..16].to_string()
            } else {
                s.fp_prefix
            };
            out.push(ipc::ServerInfo {
                name: s.name,
                host: s.host,
                port: u32::from(s.port),
                fp_prefix,
                fp_full,
            });
        }
        Ok(out)
    }

    pub async fn set_server_auto(&self, addr: &str, fingerprint: &str) -> anyhow::Result<()> {
        let normalized = normalize_addr(addr);
        if normalized.is_empty() {
            anyhow::bail!("服务器地址不能为空");
        }
        if let Some(problem) = server_addr_problem(&normalized) {
            anyhow::bail!("服务器地址不可用：{problem}");
        }
        let fp = if fingerprint.trim().is_empty() {
            net_client::probe_server_fingerprint(&normalized).await?
        } else {
            fingerprint.trim().to_lowercase()
        };
        self.set_server(&normalized, &fp)
    }

    pub fn set_server(&self, addr: &str, fingerprint: &str) -> anyhow::Result<()> {
        let normalized = normalize_addr(addr);
        if normalized.is_empty() {
            anyhow::bail!("服务器地址不能为空");
        }
        if let Some(problem) = server_addr_problem(&normalized) {
            anyhow::bail!("服务器地址不可用：{problem}");
        }
        {
            let mut s = self.settings.write().unwrap();
            s.server_addr = normalized.clone();
            if !fingerprint.is_empty() {
                s.server_fingerprint = fingerprint.to_lowercase();
            }
        }
        let db = self.db.lock().unwrap();
        db.set_setting("server_addr", &normalized)?;
        db.set_setting("relay_addr", &normalized)?;
        if !fingerprint.is_empty() {
            db.set_setting("server_fingerprint", &fingerprint.to_lowercase())?;
        }
        Ok(())
    }

    pub async fn register_account(
        self: &Arc<Self>,
        user_id: &str,
        nickname: &str,
        addr: &str,
        fingerprint: &str,
        password: &str,
    ) -> anyhow::Result<ipc::Account> {
        self.register_account_with_avatar(user_id, nickname, addr, fingerprint, password, "")
            .await
    }

    pub async fn register_account_with_avatar(
        self: &Arc<Self>,
        user_id: &str,
        nickname: &str,
        addr: &str,
        fingerprint: &str,
        password: &str,
        avatar: &str,
    ) -> anyhow::Result<ipc::Account> {
        let uid = user_id.trim();
        if uid.len() < 2 || uid.len() > 32 || !uid.chars().all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-') {
            anyhow::bail!("账号需为 2–32 位字母、数字、下划线或短横线");
        }
        let nick = nickname.trim();
        if nick.is_empty() || nick.chars().count() > 64 {
            anyhow::bail!("昵称不能为空且不超过 64 字");
        }
        if avatar.len() > 131_072 {
            anyhow::bail!("头像图片过大");
        }
        if password.chars().count() < 6 {
            anyhow::bail!("密码至少 6 位");
        }
        let normalized_addr = normalize_addr(addr);
        if normalized_addr.is_empty() {
            anyhow::bail!("服务器地址不能为空");
        }
        if let Some(problem) = server_addr_problem(&normalized_addr) {
            anyhow::bail!("服务器地址不可用：{problem}");
        }
        let fp = if fingerprint.trim().is_empty() {
            net_client::probe_server_fingerprint(&normalized_addr).await?
        } else {
            fingerprint.trim().to_lowercase()
        };
        self.set_server(&normalized_addr, &fp)?;

        // Each account gets its own directory `<data_dir>/<uid>/{chat_data,chat_files}`.
        // Reuse keys if re-registering the active account; refuse to overwrite a different local account.
        let current_acc = self.account.read().unwrap().clone();
        let target_acct_dir = self.data_dir.join(sanitize_account_dir(uid));
        let target_db_path = target_acct_dir.join("chat_data/messages.db");
        let reuse_current = current_acc.as_ref().map(|a| a.user_id == uid).unwrap_or(false);
        if !reuse_current && target_db_path.is_file() {
            anyhow::bail!("账号 {} 已在本机存在，请直接登录", uid);
        }

        let (id, spk, opks) = if reuse_current {
            let a = current_acc.unwrap();
            (a.identity, a.spk, a.opks)
        } else {
            let id = IdentityKeyPair::generate();
            let spk = SignedPreKey::generate(1, &id);
            let opks: Vec<OneTimePreKey> = (1..=20).map(OneTimePreKey::generate).collect();
            (id, spk, opks)
        };

        let cfg = build_pinned_tls_config(self.settings_data().server_fingerprint);
        net_client::register_http(
            &normalized_addr,
            cfg,
            uid,
            nick,
            avatar,
            &id,
            &spk,
            &opks,
        )
        .await?;

        if !reuse_current || self.current_account_dir() != target_acct_dir {
            self.switch_account_storage(uid, true)?;
        }

        {
            let db = self.db.lock().unwrap();
            db.save_identity(uid, nick, &id, &spk, &opks)?;
            db.update_account_profile(nick, avatar)?;
            store_login_password(&db, password)?;
        }
        {
            let mut acc = self.account.write().unwrap();
            *acc = Some(Account {
                user_id: uid.to_string(),
                nickname: nick.to_string(),
                avatar: avatar.to_string(),
                identity: id,
                spk,
                opks,
            });
        }
        self.login(uid, password).await
    }

    fn switch_account_storage(&self, uid: &str, preserve_settings: bool) -> anyhow::Result<()> {
        let safe = sanitize_account_dir(uid);
        let acct_dir = self.data_dir.join(&safe);
        let chat_data_dir = acct_dir.join("chat_data");
        let chat_files_dir = acct_dir.join("chat_files");
        std::fs::create_dir_all(&chat_data_dir)?;
        std::fs::create_dir_all(chat_files_dir.join("thumbs"))?;

        let new_vault = vault::load_or_create_vault_key(&chat_data_dir)?;
        let new_db = LocalDb::open(&chat_data_dir.join("messages.db"), new_vault.clone())?;
        if preserve_settings {
            let s = self.settings_data();
            let _ = new_db.set_setting("theme", &s.theme);
            let _ = new_db.set_setting("enter_sends", if s.enter_sends { "1" } else { "0" });
            let _ = new_db.set_setting("close_to_tray", if s.close_to_tray { "1" } else { "0" });
            let _ = new_db.set_setting("notifications", if s.notifications { "1" } else { "0" });
            if !s.server_addr.is_empty() {
                let _ = new_db.set_setting("server_addr", &s.server_addr);
                let _ = new_db.set_setting("relay_addr", &s.server_addr);
            }
            if !s.server_fingerprint.is_empty() {
                let _ = new_db.set_setting("server_fingerprint", &s.server_fingerprint);
            }
        }
        let loaded_settings = load_settings_from_db(&new_db)?;
        let loaded_account = load_account_from_db(&new_db)?;

        *self.db.lock().unwrap() = new_db;
        *self.vault.write().unwrap() = new_vault;
        *self.account_dir.write().unwrap() = acct_dir;
        *self.settings.write().unwrap() = loaded_settings;
        *self.account.write().unwrap() = loaded_account;
        self.presence.write().unwrap().clear();

        let _ = std::fs::write(self.data_dir.join("active_account"), &safe);
        Ok(())
    }

    pub async fn login(self: &Arc<Self>, user_id: &str, password: &str) -> anyhow::Result<ipc::Account> {
        let req_uid = user_id.trim();
        let active_uid = self.account_summary().map(|(u, _)| u);
        if !req_uid.is_empty() && active_uid.as_deref() != Some(req_uid) {
            let safe = sanitize_account_dir(req_uid);
            let candidate_data = self.data_dir.join(&safe).join("chat_data");
            let candidate_db_path = candidate_data.join("messages.db");
            if !candidate_db_path.is_file() {
                anyhow::bail!("本机未找到账号 {}，请先注册", req_uid);
            }
            // Verify password against the target account's vault before switching active state.
            let candidate_vault = vault::load_or_create_vault_key(&candidate_data)?;
            let candidate_db = LocalDb::open(&candidate_db_path, candidate_vault)?;
            let salt = candidate_db.get_setting("login_password_salt")?.unwrap_or_default();
            let hash = candidate_db.get_setting("login_password_hash")?.unwrap_or_default();
            if hash.is_empty() {
                if password.chars().count() < 6 {
                    anyhow::bail!("首次登录请设置至少 6 位本机密码");
                }
                store_login_password(&candidate_db, password)?;
            } else if !verify_login_password(&salt, &hash, password) {
                anyhow::bail!("密码错误");
            }
            drop(candidate_db);
            self.switch_account_storage(req_uid, false)?;
        }

        let acc = self.require_account()?;
        if !req_uid.is_empty() && acc.user_id != req_uid {
            anyhow::bail!("本机账号为 {}，无法登录 {}", acc.user_id, req_uid);
        }
        {
            let db = self.db.lock().unwrap();
            let salt = db.get_setting("login_password_salt")?.unwrap_or_default();
            let hash = db.get_setting("login_password_hash")?.unwrap_or_default();
            if hash.is_empty() {
                if password.chars().count() < 6 {
                    anyhow::bail!("首次登录请设置至少 6 位本机密码");
                }
                store_login_password(&db, password)?;
            } else if !verify_login_password(&salt, &hash, password) {
                anyhow::bail!("密码错误");
            }
        }
        if let Some(old) = self.net.lock().await.take() {
            old.shutdown().await;
        }
        // If a previously saved address is invalid or non-IPv4, repair it from
        // fresh IPv4 LAN discovery before spawning the reconnect loop.
        let usable_addr = self.resolve_usable_server().await?;
            let session = net_client::spawn_net(
                usable_addr,
                self.settings_data().server_fingerprint,
                acc.user_id.clone(),
                acc.identity.clone(),
            );
        *self.net.lock().await = Some(session.handle);
        self.logged_in.store(true, Ordering::SeqCst);
        *self.connection.write().unwrap() = "connecting".into();
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::Connection(ipc::ConnectionStateEvent {
                state: "connecting".into(),
                detail: "正在连接中继服务器".into(),
            })),
        });
        let core = self.clone();
        tokio::spawn(async move { core.run_event_loop(session.events).await });
        Ok(account_proto(&acc, &self.settings_data()))
    }

    pub async fn update_profile(
        self: &Arc<Self>,
        nickname: &str,
        avatar: &str,
    ) -> anyhow::Result<ipc::Account> {
        let nick = nickname.trim();
        if nick.is_empty() || nick.chars().count() > 64 {
            anyhow::bail!("昵称不能为空且不超过 64 字");
        }
        if avatar.len() > 131_072 {
            anyhow::bail!("头像图片过大");
        }
        let mut acc = self.require_account()?;
        acc.nickname = nick.to_string();
        acc.avatar = avatar.to_string();
        {
            let db = self.db.lock().unwrap();
            db.update_account_profile(&acc.nickname, &acc.avatar)?;
            db.set_setting("profile_dirty", "1")?;
        }
        {
            let mut guard = self.account.write().unwrap();
            *guard = Some(acc.clone());
        }
        if let Ok(addr) = self.server_addr() {
            let cfg = self.tls_cfg();
            let profile_group = self
                .db
                .lock()
                .unwrap()
                .get_setting("profile_group")
                .ok()
                .flatten()
                .unwrap_or_default();
            if net_client::update_profile_http(
                &addr,
                cfg,
                &acc.user_id,
                &acc.nickname,
                &acc.avatar,
                &profile_group,
                &acc.identity,
            )
            .await
            .is_ok()
            {
                let _ = self.db.lock().unwrap().set_setting("profile_dirty", "0");
            }
        }
        Ok(account_proto(&acc, &self.settings_data()))
    }

    pub async fn logout(&self) {
        if let Some(net) = self.net.lock().await.take() {
            net.shutdown().await;
        }
        self.logged_in.store(false, Ordering::SeqCst);
        *self.connection.write().unwrap() = "offline".into();
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::LoggedOut(ipc::LoggedOutEvent {
                reason: "已退出登录".into(),
            })),
        });
    }

    async fn run_event_loop(self: Arc<Self>, mut rx: broadcast::Receiver<NetEvent>) {
        let mut sync_tick = tokio::time::interval(Duration::from_secs(15));
        sync_tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
        sync_tick.tick().await;
        loop {
            tokio::select! {
                _ = sync_tick.tick() => {
                    if self.connection_state() == "online" {
                        let _ = self.sync_directory_contacts(true).await;
                        let ids = self
                            .db
                            .lock()
                            .unwrap()
                            .list_contacts()
                            .map(|v| v.into_iter().map(|c| c.user_id).collect::<Vec<_>>())
                            .unwrap_or_default();
                        if !ids.is_empty() {
                            self.refresh_presence(ids).await;
                        }
                    }
                    continue;
                }
                ev = rx.recv() => {
                    match ev {
                        Ok(NetEvent::Connected) => {
                            self.set_connection("online", "已连接");
                            if let Err(e) = self.flush_profile_dirty().await {
                                warn!(error = %e, "flush profile failed");
                            }
                            if let Err(e) = self.flush_outbox().await {
                                warn!(error = %e, "flush outbox failed");
                            }
                            if let Err(e) = self.sync_groups().await {
                                warn!(error = %e, "sync groups failed");
                            }
                            if let Err(e) = self.replenish_opks().await {
                                warn!(error = %e, "replenish opks failed");
                            }
                            if let Err(e) = self.resume_transfers().await {
                                warn!(error = %e, "resume transfers failed");
                            }
                            let _ = self.sync_directory_contacts(true).await;
                            let contact_ids = self
                                .db
                                .lock()
                                .unwrap()
                                .list_contacts()
                                .map(|v| v.into_iter().map(|c| c.user_id).collect::<Vec<_>>())
                                .unwrap_or_default();
                            self.refresh_presence(contact_ids).await;
                            self.emit(ipc::CoreEvent {
                                kind: Some(ipc::core_event::Kind::Connection(ipc::ConnectionStateEvent {
                                    state: "online".into(),
                                    detail: "已连接".into(),
                                })),
                            });
                        }
                        Ok(NetEvent::Disconnected(detail)) => {
                            self.set_connection("offline", &detail);
                        }
                        Ok(NetEvent::AuthFailed(detail)) => {
                            self.set_connection("error", &detail);
                        }
                        Ok(NetEvent::Kicked(reason)) => {
                            self.logged_in.store(false, Ordering::SeqCst);
                            self.set_connection("offline", &reason);
                            self.emit(ipc::CoreEvent {
                                kind: Some(ipc::core_event::Kind::LoggedOut(ipc::LoggedOutEvent { reason })),
                            });
                            break;
                        }
                        Ok(NetEvent::Delivered(deliver)) => {
                            if let Err(e) = self.handle_delivery(deliver).await {
                                warn!(error = %e, "incoming delivery handling failed");
                                let _ = self.ack(&[]).await;
                            }
                        }
                        Ok(NetEvent::GroupStatePushed(sync)) => {
                            if let Err(e) = self.handle_group_state_push(sync).await {
                                warn!(error = %e, "group state push failed");
                            }
                        }
                        Ok(NetEvent::GroupDissolvedPushed(msg)) => {
                            if let Err(e) = self.handle_group_dissolved(&msg).await {
                                warn!(error = %e, "group dissolved push handling failed");
                            }
                        }
                        Ok(NetEvent::ProfileUpdated(profile)) => {
                            let is_self = self
                                .account_summary()
                                .map(|(id, _)| id == profile.user_id)
                                .unwrap_or(false);
                            let needs_dir_sync = !is_self
                                && self
                                    .db
                                    .lock()
                                    .unwrap()
                                    .get_contact(&profile.user_id)
                                    .ok()
                                    .flatten()
                                    .map(|c| c.ik_sign_pub.is_empty())
                                    .unwrap_or(true);
                            self.handle_profile_updated(profile);
                            if needs_dir_sync {
                                let _ = self.sync_directory_contacts(true).await;
                            }
                        }
                        Ok(NetEvent::Toast(t)) => self.toast(t, 1),
                        Err(broadcast::error::RecvError::Closed) => break,
                        Err(broadcast::error::RecvError::Lagged(_)) => continue,
                    }
                }
            }
        }
    }

    async fn flush_profile_dirty(&self) -> anyhow::Result<()> {
        let dirty = self
            .db
            .lock()
            .unwrap()
            .get_setting("profile_dirty")
            .ok()
            .flatten()
            .as_deref()
            == Some("1");
        if !dirty {
            return Ok(());
        }
        let acc = self.require_account()?;
        let addr = self.server_addr()?;
        let profile_group = self
            .db
            .lock()
            .unwrap()
            .get_setting("profile_group")
            .ok()
            .flatten()
            .unwrap_or_default();
        net_client::update_profile_http(
            &addr,
            self.tls_cfg(),
            &acc.user_id,
            &acc.nickname,
            &acc.avatar,
            &profile_group,
            &acc.identity,
        )
        .await?;
        let _ = self.db.lock().unwrap().set_setting("profile_dirty", "0");
        Ok(())
    }

    fn handle_profile_updated(&self, p: shared_proto::relay::ProfileUpdated) {
        if let Some((my_id, _)) = self.account_summary() {
            if my_id == p.user_id {
                return;
            }
        }
        let (updated_contact, conv_to_emit, groups_changed) = {
            let db = self.db.lock().unwrap();
            let _ = db.upsert_profile(&p.user_id, &p.display_name, Some(&p.avatar));
            let before = db.get_contact(&p.user_id).ok().flatten();
            let _ = db.update_contact_profile(
                &p.user_id,
                &p.display_name,
                &p.avatar,
                &p.group,
            );
            let c = db.get_contact(&p.user_id).ok().flatten();
            let group_changed = before
                .as_ref()
                .map(|b| b.profile_group != p.group)
                .unwrap_or(false);
            let conv_id = format!("direct:{}", p.user_id);
            if let Some(ref cr) = c {
                if cr.remark_name.is_empty() && !p.display_name.is_empty() {
                    let _ = db.set_conversation_title(&conv_id, &p.display_name);
                }
            }
            (c, conv_id, group_changed)
        };
        if let Some(c) = updated_contact {
            let online = self.is_online(&c.user_id);
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::ContactChanged(
                    ipc::ContactChangedEvent {
                        contact: Some(contact_proto(&c, online)),
                    },
                )),
            });
            if let Ok(conv_dto) = self.build_conversation(&conv_to_emit) {
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::ConversationChanged(
                        ipc::ConversationChangedEvent {
                            conversation: Some(conv_dto),
                        },
                    )),
                });
            }
            if groups_changed {
                let groups = self.contact_groups();
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::ContactGroupsChanged(
                        ipc::ContactGroupsChangedEvent {
                            groups: Some(groups),
                        },
                    )),
                });
            }
        }
    }

    async fn ack(&self, uuids: &[String]) -> anyhow::Result<()> {
        if uuids.is_empty() {
            return Ok(());
        }
        if let Some(net) = self.net_handle().await {
            let _ = net
                .fire(ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::DeliveryAck(DeliveryAck {
                        msg_uuids: uuids.to_vec(),
                    })),
                })
                .await;
        }
        Ok(())
    }

    async fn flush_outbox(&self) -> anyhow::Result<()> {
        let rows = { self.db.lock().unwrap().list_pending_outbox()? };
        for (msg_uuid, _conv, target_type, target_id, epoch, wire) in rows {
            let (tt, target_id_parsed) = match target_type {
                1 => (TargetType::Direct, target_id.clone()),
                2 => (TargetType::Group, target_id.clone()),
                _ => continue,
            };
            let envelope = ServerEnvelope {
                seq_id: 0,
                payload: Some(server_envelope::Payload::SendCipherMessage(SendCipherMessage {
                    msg_uuid: msg_uuid.clone(),
                    target_type: tt as i32,
                    target_id: target_id_parsed,
                    group_epoch: epoch,
                    ciphertext_payload: wire,
                    sender_timestamp_ms: now_ms(),
                })),
            };
            if let Some(net) = self.net_handle().await {
                if net.fire(envelope).await.is_ok() {
                    let db = self.db.lock().unwrap();
                    db.remove_outbox(&msg_uuid)?;
                    db.update_message_status(&msg_uuid, "Sent")?;
                }
            }
        }
        Ok(())
    }

    async fn replenish_opks(&self) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        if acc.opks.len() >= 5 {
            return Ok(());
        }
        let db = self.db.lock().unwrap();
        let max_id = acc.opks.iter().map(|o| o.opk_id).max().unwrap_or(0);
        drop(db);
        let new_opks: Vec<OneTimePreKey> = (1..=20)
            .map(|i| OneTimePreKey::generate(max_id + i))
            .collect();
        let upload = PreKeyUpload {
            ik_sign_pub: acc.identity.sign_public.to_vec(),
            ik_dh_pub: acc.identity.dh_public.to_vec(),
            identity_binding_sig: acc.identity.binding_signature.clone(),
            spk_id: acc.spk.spk_id,
            spk_pub: acc.spk.public.to_vec(),
            spk_sig: acc.spk.signature.clone(),
            one_time_prekeys: new_opks
                .iter()
                .map(|o| shared_proto::relay::OneTimePreKey {
                    opk_id: o.opk_id,
                    opk_pub: o.public.to_vec(),
                })
                .collect(),
        };
        if let Some(net) = self.net_handle().await {
            let _ = net
                .fire(ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::PrekeyUpload(upload)),
                })
                .await;
            let db = self.db.lock().unwrap();
            db.save_opks(&new_opks)?;
            drop(db);
            let mut acc = self.account.write().unwrap();
            if let Some(a) = acc.as_mut() {
                a.opks = new_opks;
            }
        }
        Ok(())
    }

    // ---- directory / contacts ------------------------------------------
    pub async fn list_directory(&self, query: &str) -> anyhow::Result<Vec<ipc::Contact>> {
        let addr = self.server_addr()?;
        let cfg = self.tls_cfg();
        let users = net_client::fetch_directory(&addr, cfg, query).await?;
        let mut out = Vec::new();
        for u in users {
            if self.account_summary().map(|(id, _)| id) == Some(u.user_id.clone()) {
                continue;
            }
            let db = self.db.lock().unwrap();
            db.upsert_profile(&u.user_id, &u.display_name, Some(&u.avatar))?;
            let existing = db.get_contact(&u.user_id)?;
            drop(db);
            let mut c = existing.unwrap_or_else(|| ContactRecord {
                user_id: u.user_id.clone(),
                ..Default::default()
            });
            if c.nickname.is_empty() || !u.display_name.is_empty() {
                c.nickname = u.display_name;
            }
            c.avatar = u.avatar;
            out.push(contact_proto(&c, self.is_online(&c.user_id)));
        }
        Ok(out)
    }

    pub async fn add_contact(
        self: &Arc<Self>,
        user_id: &str,
        nickname: &str,
    ) -> anyhow::Result<ipc::Contact> {
        let acc = self.require_account()?;
        if user_id == acc.user_id {
            anyhow::bail!("不能添加自己为联系人");
        }
        if let Some(c) = { self.db.lock().unwrap().get_contact(user_id)? } {
            return Ok(contact_proto(&c, self.is_online(user_id)));
        }
        let bundle = self.fetch_bundle(user_id).await?;
        let avatar = self
            .db
            .lock()
            .unwrap()
            .get_profile_avatar(user_id)
            .unwrap_or_default();
        let c = ContactRecord {
            user_id: user_id.to_string(),
            remark_name: String::new(),
            nickname: nickname.to_string(),
            ik_sign_pub: bundle.ik_sign_pub.to_vec(),
            ik_dh_pub: bundle.ik_dh_pub.to_vec(),
            safety_verified: false,
            key_changed_unacked: false,
            blocked: false,
            avatar,
            profile_group: String::new(),
        };
        {
            let db = self.db.lock().unwrap();
            db.upsert_contact(&c)?;
            db.upsert_profile(user_id, nickname, None)?;
            db.ensure_conversation(&format!("direct:{user_id}"), "direct", user_id, nickname)?;
        }
        self.query_presence(&[user_id.to_string()]).await;
        let online = self.is_online(user_id);
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::ContactChanged(ipc::ContactChangedEvent {
                contact: Some(contact_proto(&c, online)),
            })),
        });
        Ok(contact_proto(&c, online))
    }

    async fn fetch_bundle(&self, peer_id: &str) -> anyhow::Result<PreKeyBundle> {
        let net = self
            .net_handle()
            .await
            .ok_or_else(|| anyhow::anyhow!("网络未连接，无法获取对方密钥"))?;
        let resp = net
            .request(
                ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::PrekeyFetchReq(PreKeyFetchReq {
                        target_user_id: peer_id.to_string(),
                    })),
                },
                Duration::from_secs(12),
            )
            .await?;
        let fetch = match resp.payload {
            Some(server_envelope::Payload::PrekeyFetchResp(r)) if r.found => r,
            _ => anyhow::bail!("服务器上没有 {} 的预密钥", peer_id),
        };
        let take32 = |v: &[u8]| -> anyhow::Result<[u8; 32]> {
            v.try_into().map_err(|_| anyhow::anyhow!("密钥长度错误"))
        };
        let bundle = PreKeyBundle {
            ik_sign_pub: take32(&fetch.ik_sign_pub)?,
            ik_dh_pub: take32(&fetch.ik_dh_pub)?,
            identity_binding_sig: fetch.identity_binding_sig,
            spk_id: fetch.spk_id,
            spk_pub: take32(&fetch.spk_pub)?,
            spk_sig: fetch.spk_sig,
            opk: if fetch.has_opk {
                Some((fetch.opk_id, take32(&fetch.opk_pub)?))
            } else {
                None
            },
        };
        bundle.verify()?;
        Ok(bundle)
    }

    pub fn list_contacts(&self) -> anyhow::Result<Vec<ipc::Contact>> {
        let list = self.db.lock().unwrap().list_contacts()?;
        Ok(list
            .iter()
            .map(|c| contact_proto(c, self.is_online(&c.user_id)))
            .collect())
    }

    pub async fn list_contacts_refreshed(&self) -> anyhow::Result<Vec<ipc::Contact>> {
        let _ = self.sync_directory_contacts(false).await;
        let ids = self
            .db
            .lock()
            .unwrap()
            .list_contacts()?
            .into_iter()
            .map(|c| c.user_id)
            .collect::<Vec<_>>();
        self.query_presence(&ids).await;
        self.list_contacts()
    }

    /// Discovers every user on the same relay automatically (no manual add
    /// needed) and syncs nickname/avatar/self-chosen group into local contacts.
    async fn sync_directory_contacts(&self, emit_events: bool) -> anyhow::Result<()> {
        let addr = match self.server_addr() {
            Ok(a) => a,
            Err(_) => return Ok(()),
        };
        let my_id = self.account_summary().map(|(id, _)| id).unwrap_or_default();
        let users = match net_client::fetch_directory(&addr, self.tls_cfg(), "").await {
            Ok(u) => u,
            Err(e) => {
                tracing::debug!(error = %e, "directory discovery failed");
                return Ok(());
            }
        };
        let mut changed: Vec<ContactRecord> = Vec::new();
        let mut groups_changed = false;
        {
            let db = self.db.lock().unwrap();
            for u in users {
                if u.user_id.is_empty() || u.user_id == my_id {
                    continue;
                }
                let _ = db.upsert_profile(&u.user_id, &u.display_name, Some(&u.avatar));
                let existing = db.get_contact(&u.user_id)?;
                let mut ik_sign_pub = Vec::new();
                if let Ok(bytes) = hex::decode(&u.ik_sign_pub_hex) {
                    if bytes.len() == 32 {
                        ik_sign_pub = bytes;
                    }
                }
                let group = u.group.trim().chars().take(40).collect::<String>();
                let mut c = existing.clone().unwrap_or_else(|| ContactRecord {
                    user_id: u.user_id.clone(),
                    ik_sign_pub: ik_sign_pub.clone(),
                    ..Default::default()
                });
                let is_new = existing.is_none();
                let previous_group = c.profile_group.clone();
                if !ik_sign_pub.is_empty() {
                    c.ik_sign_pub = ik_sign_pub;
                }
                if !u.display_name.is_empty() {
                    c.nickname = u.display_name.clone();
                }
                c.avatar = u.avatar.clone();
                c.profile_group = group;
                let changed_now = is_new
                    || previous_group != c.profile_group
                    || existing
                        .as_ref()
                        .map(|e| {
                            e.nickname != c.nickname
                                || e.avatar != c.avatar
                                || e.ik_sign_pub != c.ik_sign_pub
                        })
                        .unwrap_or(true);
                if changed_now {
                    if previous_group != c.profile_group {
                        groups_changed = true;
                    }
                    db.upsert_contact(&c)?;
                    changed.push(c);
                }
            }
        }
        if changed.is_empty() {
            return Ok(());
        }
        if emit_events {
            let changed_ids: Vec<String> = changed.iter().map(|c| c.user_id.clone()).collect();
            self.query_presence(&changed_ids).await;
            let db = self.db.lock().unwrap();
            for c in &changed {
                if let Ok(Some(fresh)) = db.get_contact(&c.user_id) {
                    self.emit(ipc::CoreEvent {
                        kind: Some(ipc::core_event::Kind::ContactChanged(
                            ipc::ContactChangedEvent {
                                contact: Some(contact_proto(&fresh, self.is_online(&fresh.user_id))),
                            },
                        )),
                    });
                }
            }
            drop(db);
            if groups_changed {
                let groups = self.contact_groups();
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::ContactGroupsChanged(
                        ipc::ContactGroupsChangedEvent {
                            groups: Some(groups),
                        },
                    )),
                });
            }
        }
        Ok(())
    }

    fn is_online(&self, user_id: &str) -> bool {
        self.presence
            .read()
            .unwrap()
            .get(user_id)
            .copied()
            .unwrap_or(false)
    }

    async fn query_presence(&self, ids: &[String]) -> Vec<ContactRecord> {
        if ids.is_empty() {
            return Vec::new();
        }
        let Some(net) = self.net_handle().await else {
            return Vec::new();
        };
        let resp = net
            .request(
                ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::PresenceQueryReq(
                        PresenceQueryReq {
                            user_ids: ids.to_vec(),
                        },
                    )),
                },
                Duration::from_secs(6),
            )
            .await;
        let online_ids = match resp {
            Ok(env) => match env.payload {
                Some(server_envelope::Payload::PresenceQueryResp(PresenceQueryResp {
                    online_user_ids,
                })) => online_user_ids,
                _ => return Vec::new(),
            },
            Err(e) => {
                warn!(error = %e, "presence query failed");
                return Vec::new();
            }
        };
        {
            let mut presence = self.presence.write().unwrap();
            for id in ids {
                presence.insert(id.clone(), online_ids.iter().any(|u| u == id));
            }
        }
        let contacts = self.db.lock().unwrap().list_contacts().unwrap_or_default();
        contacts
            .into_iter()
            .filter(|c| ids.iter().any(|id| id == &c.user_id))
            .collect()
    }

    async fn refresh_presence(&self, ids: Vec<String>) {
        let before: std::collections::HashMap<String, bool> = {
            let presence = self.presence.read().unwrap();
            ids.iter()
                .map(|id| (id.clone(), presence.get(id).copied().unwrap_or(false)))
                .collect()
        };
        let contacts = self.query_presence(&ids).await;
        for c in contacts {
            let now = self.is_online(&c.user_id);
            let was = before.get(&c.user_id).copied().unwrap_or(false);
            if was == now {
                continue;
            }
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::ContactChanged(ipc::ContactChangedEvent {
                    contact: Some(contact_proto(&c, now)),
                })),
            });
        }
    }

    pub fn update_contact(&self, peer_id: &str, remark: Option<&str>, blocked: Option<bool>) -> anyhow::Result<()> {
        let db = self.db.lock().unwrap();
        db.update_contact_fields(peer_id, remark, blocked)?;
        if let Some(r) = remark {
            if !r.is_empty() {
                db.set_conversation_title(&format!("direct:{peer_id}"), r)?;
            }
        }
        Ok(())
    }

    /// Groups are derived from each user's own profile group: a contact's group
    /// is chosen by that contact and cannot be edited by anyone else.
    pub fn contact_groups(&self) -> ipc::ContactGroupList {
        let my_id = self
            .account_summary()
            .map(|(id, _)| id)
            .unwrap_or_default();
        let my_group = self
            .db
            .lock()
            .unwrap()
            .get_setting("profile_group")
            .ok()
            .flatten()
            .unwrap_or_default()
            .trim()
            .to_string();
        let contacts = self
            .db
            .lock()
            .unwrap()
            .list_contacts()
            .unwrap_or_default();
        let mut map: std::collections::BTreeMap<String, Vec<String>> =
            std::collections::BTreeMap::new();
        if !my_id.is_empty() && !my_group.is_empty() {
            map.entry(my_group).or_default().push(my_id.clone());
        }
        for c in contacts {
            if c.user_id == my_id {
                continue;
            }
            let g = c.profile_group.trim();
            if !g.is_empty() {
                map.entry(g.to_string()).or_default().push(c.user_id);
            }
        }
        let groups = map
            .into_iter()
            .map(|(name, member_ids)| ipc::ContactGroup {
                group_id: name.clone(),
                name,
                member_ids,
            })
            .collect();
        ipc::ContactGroupList { groups }
    }

    /// Only the caller's own membership is accepted; attempts to move other
    /// users between groups are ignored. The new group is published through the
    /// signed profile update so every peer sees it.
    pub async fn save_contact_groups(
        self: &Arc<Self>,
        groups: Vec<ipc::ContactGroup>,
    ) -> anyhow::Result<ipc::ContactGroupList> {
        let acc = self.require_account()?;
        let mut my_group = String::new();
        for group in &groups {
            if group.member_ids.iter().any(|id| id == &acc.user_id) {
                let name = group.name.trim();
                if !name.is_empty() {
                    my_group = name.chars().take(40).collect();
                }
                break;
            }
        }
        {
            let db = self.db.lock().unwrap();
            db.set_setting("profile_group", &my_group)?;
            db.set_setting("profile_dirty", "1")?;
        }
        if let Ok(addr) = self.server_addr() {
            if net_client::update_profile_http(
                &addr,
                self.tls_cfg(),
                &acc.user_id,
                &acc.nickname,
                &acc.avatar,
                &my_group,
                &acc.identity,
            )
            .await
            .is_ok()
            {
                let _ = self.db.lock().unwrap().set_setting("profile_dirty", "0");
            }
        }
        let list = self.contact_groups();
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::ContactGroupsChanged(
                ipc::ContactGroupsChangedEvent {
                    groups: Some(list.clone()),
                },
            )),
        });
        Ok(list)
    }

    pub fn safety_number(&self, peer_id: &str) -> anyhow::Result<ipc::SafetyInfo> {
        let acc = self.require_account()?;
        let contact = self
            .db
            .lock()
            .unwrap()
            .get_contact(peer_id)?
            .ok_or_else(|| anyhow::anyhow!("联系人不存在"))?;
        if contact.ik_sign_pub.len() != 32 || contact.ik_dh_pub.len() != 32 {
            anyhow::bail!("对方身份密钥不完整，请重新添加联系人");
        }
        let mut a_sign = [0u8; 32];
        let mut a_dh = [0u8; 32];
        a_sign.copy_from_slice(&contact.ik_sign_pub);
        a_dh.copy_from_slice(&contact.ik_dh_pub);
        let digits = compute_safety_number(
            &acc.user_id,
            &acc.identity.sign_public,
            &acc.identity.dh_public,
            &contact.user_id,
            &a_sign,
            &a_dh,
        );
        let qr = serde_json::json!({
            "v": 1,
            "user": acc.user_id,
            "sign": hex::encode(acc.identity.sign_public),
            "dh": hex::encode(acc.identity.dh_public),
            "peer": peer_id,
        })
        .to_string();
        Ok(ipc::SafetyInfo {
            digits,
            qr_payload: qr,
            verified: contact.safety_verified,
            peer_id: peer_id.to_string(),
        })
    }

    pub fn set_verified(&self, peer_id: &str, verified: bool) -> anyhow::Result<()> {
        self.db
            .lock()
            .unwrap()
            .set_contact_verified(peer_id, verified)?;
        Ok(())
    }

    // ---- conversations / messages --------------------------------------
    pub fn list_conversations(&self) -> anyhow::Result<Vec<ipc::Conversation>> {
        let list = self.db.lock().unwrap().list_conversations()?;
        Ok(list.iter().map(|c| self.conversation_proto(c)).collect())
    }

    fn conversation_proto(&self, c: &ConversationRecord) -> ipc::Conversation {
        let mut title = c.title.clone();
        if title.is_empty() {
            if c.conv_type == "direct" {
                title = self.display_name(&c.peer_id);
            } else {
                title = "群聊".into();
            }
        }
        ipc::Conversation {
            conv_id: c.conv_id.clone(),
            conv_type: c.conv_type.clone(),
            peer_id: c.peer_id.clone(),
            title,
            last_msg_preview: c.last_msg_preview.clone(),
            last_msg_at_ms: c.last_msg_at_ms,
            unread_count: c.unread_count,
            at_me_count: c.at_me_count,
            pinned: c.is_pinned,
            muted: c.is_muted,
            draft: c.draft_text.clone(),
            member_ids: c.member_ids.clone(),
        }
    }

    pub fn display_name(&self, user_id: &str) -> String {
        if let Some((uid, _)) = self.account_summary() {
            if uid == user_id {
                return self.account_summary().map(|(_, n)| n).unwrap_or(uid);
            }
        }
        if let Ok(db) = self.db.lock() {
            if let Ok(Some(c)) = db.get_contact(user_id) {
                if !c.remark_name.is_empty() {
                    return c.remark_name;
                }
                if !c.nickname.is_empty() {
                    return c.nickname;
                }
            }
            if let Ok(n) = db.get_profile(user_id) {
                if !n.is_empty() {
                    return n;
                }
            }
        }
        user_id.to_string()
    }

    pub fn list_messages(
        &self,
        conv_id: &str,
        before_local_id: i64,
        limit: u32,
    ) -> anyhow::Result<(Vec<ipc::Message>, bool)> {
        let lim = if limit == 0 { PAGE_SIZE } else { limit as usize };
        let (rows, has_more) = self
            .db
            .lock()
            .unwrap()
            .list_messages(conv_id, before_local_id, lim.min(200))?;
        let mut msgs = Vec::new();
        for m in &rows {
            if let Ok(dto) = self.message_proto(m) {
                msgs.push(dto);
            }
        }
        Ok((msgs, has_more))
    }

    fn message_proto(&self, m: &StoredMessage) -> anyhow::Result<ipc::Message> {
        let payload: ContentPayload = serde_json::from_str(&m.content_json).unwrap_or_default();
        let acc_id = self.account_summary().map(|(id, _)| id).unwrap_or_default();
        let is_mine = m.sender_id == acc_id;

        let text = payload.text.clone();

        let attachment = if let Some(aid) = &m.attachment_id {
            self.db.lock().unwrap().get_attachment(aid)?.map(|a| attachment_proto(&a))
        } else {
            None
        };

        let (reply_preview, reply_sender_name, reply_image_path) = match &m.reply_to_msg_uuid {
            Some(uuid) => {
                let orig_opt = { self.db.lock().unwrap().get_message(uuid).ok().flatten() };
                orig_opt
                    .map(|orig| {
                        let p: ContentPayload =
                            serde_json::from_str(&orig.content_json).unwrap_or_default();
                        let s = p.preview();
                        let preview = if s.chars().count() > 40 {
                            format!("{}…", s.chars().take(40).collect::<String>())
                        } else {
                            s
                        };
                        let sender = if orig.sender_id == acc_id {
                            self.account_summary()
                                .map(|(_, n)| if n.is_empty() { acc_id.clone() } else { n })
                                .unwrap_or_else(|| acc_id.clone())
                        } else {
                            self.display_name(&orig.sender_id)
                        };
                        let img_path = if let Some(aid) = &orig.attachment_id {
                            let att_opt = {
                                self.db
                                    .lock()
                                    .unwrap()
                                    .get_attachment(aid)
                                    .ok()
                                    .flatten()
                            };
                            att_opt
                                .filter(|a| a.is_image)
                                .and_then(|a| {
                                    if !a.local_path.is_empty()
                                        && Path::new(&a.local_path).is_file()
                                    {
                                        Some(a.local_path)
                                    } else if !a.thumb_path.is_empty()
                                        && Path::new(&a.thumb_path).is_file()
                                    {
                                        Some(a.thumb_path)
                                    } else {
                                        None
                                    }
                                })
                                .unwrap_or_default()
                        } else {
                            String::new()
                        };
                        (preview, sender, img_path)
                    })
                    .unwrap_or_default()
            }
            None => (String::new(), String::new(), String::new()),
        };

        Ok(ipc::Message {
            local_id: m.local_id.max(0) as u64,
            msg_uuid: m.msg_uuid.clone(),
            conv_id: m.conv_id.clone(),
            sender_id: m.sender_id.clone(),
            sender_name: if is_mine {
                self.account_summary().map(|(_, n)| n).unwrap_or_default()
            } else {
                self.display_name(&m.sender_id)
            },
            msg_type: m.msg_type.clone(),
            text,
            reply_to_uuid: m.reply_to_msg_uuid.clone().unwrap_or_default(),
            reply_preview,
            reply_sender_name,
            reply_image_path,
            send_status: m.send_status.clone(),
            created_at_ms: m.created_at_ms,
            is_revoked: m.is_revoked,
            is_mine,
            mentioned_ids: payload.mentions.clone(),
            at_all: payload.at_all,
            attachment,
        })
    }

    fn build_conversation(&self, conv_id: &str) -> anyhow::Result<ipc::Conversation> {
        let c = self
            .db
            .lock()
            .unwrap()
            .get_conversation(conv_id)?
            .ok_or_else(|| anyhow::anyhow!("会话不存在"))?;
        Ok(self.conversation_proto(&c))
    }

    // ---- sending --------------------------------------------------------
    fn ensure_conversation_for_send(&self, conv_id: &str) -> anyhow::Result<ConversationRecord> {
        if let Some(c) = self
            .db
            .lock()
            .unwrap()
            .get_conversation(conv_id)?
        {
            return Ok(c);
        }
        let Some(peer) = conv_id.strip_prefix("direct:") else {
            anyhow::bail!("会话不存在");
        };
        if peer.is_empty() {
            anyhow::bail!("会话不存在");
        }
        let title = self.display_name(peer);
        let db = self.db.lock().unwrap();
        db.ensure_conversation(conv_id, "direct", peer, &title)?;
        db.get_conversation(conv_id)?
            .ok_or_else(|| anyhow::anyhow!("会话不存在"))
    }

    pub async fn send_text(
        self: &Arc<Self>,
        req: &ipc::SendText,
    ) -> anyhow::Result<ipc::SendResult> {
        let acc = self.require_account()?;
        let conv = self.ensure_conversation_for_send(&req.conv_id)?;
        if self
            .db
            .lock()
            .unwrap()
            .get_contact(&conv.peer_id)
            .ok()
            .flatten()
            .map(|c| c.blocked)
            .unwrap_or(false)
        {
            anyhow::bail!("已屏蔽该联系人");
        }
        let text = req.text.trim_end().to_string();
        if text.is_empty() {
            anyhow::bail!("消息不能为空");
        }
        if text.chars().count() > 20_000 {
            anyhow::bail!("消息过长");
        }
        let payload = ContentPayload {
            text: text.clone(),
            reply_to: if req.reply_to_uuid.is_empty() {
                None
            } else {
                Some(req.reply_to_uuid.clone())
            },
            mentions: req.mentioned_ids.clone(),
            at_all: req.at_all,
            nickname: Some(acc.nickname.clone()),
            sent_at_ms: now_ms(),
            ..Default::default()
        };
        let uuid = Uuid::new_v4().to_string();
        let msg = StoredMessage {
            local_id: 0,
            msg_uuid: uuid.clone(),
            conv_id: conv.conv_id.clone(),
            sender_id: acc.user_id.clone(),
            sender_name: acc.nickname.clone(),
            msg_type: "Text".into(),
            content_json: serde_json::to_string(&payload)?,
            reply_to_msg_uuid: payload.reply_to.clone(),
            send_status: "Sending".into(),
            created_at_ms: now_ms(),
            is_revoked: false,
            attachment_id: None,
        };
        let preview = payload.preview();

        if conv.conv_type == "group" {
            self.ensure_my_group_key(&conv.peer_id).await?;
            let _guard = self.crypto_lock.lock().await;
            let (wire, sk) = self.seal_group(&acc, &conv.peer_id, &payload)?;
            let local_id = self
                .db
                .lock()
                .unwrap()
                .commit_outgoing_group_message(&sk, &msg, &preview)?;
            drop(_guard);
            let sent = self
                .transmit(&uuid, &conv.conv_id, TargetType::Group, &conv.peer_id, sk.epoch, &wire)
                .await;
            self.finish_send(&uuid, sent)?;
            if let Ok(conv_proto) = self.build_conversation(&conv.conv_id) {
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::ConversationChanged(
                        ipc::ConversationChangedEvent {
                            conversation: Some(conv_proto),
                        },
                    )),
                });
            }
            Ok(ipc::SendResult {
                msg_uuid: uuid,
                local_id: local_id.max(0) as u64,
            })
        } else {
            let _guard = self.crypto_lock.lock().await;
            let (wire, session) = self.seal_direct(&acc, &conv.peer_id, &uuid, &payload).await?;
            let local_id = self.db.lock().unwrap().commit_message_and_ratchet(
                &conv.peer_id,
                &session,
                &msg,
                &preview,
                false,
                false,
            )?;
            drop(_guard);
            let sent = self
                .transmit(&uuid, &conv.conv_id, TargetType::Direct, &conv.peer_id, 0, &wire)
                .await;
            self.finish_send(&uuid, sent)?;
            let conv_proto = self.build_conversation(&conv.conv_id)?;
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::ConversationChanged(
                    ipc::ConversationChangedEvent {
                        conversation: Some(conv_proto),
                    },
                )),
            });
            Ok(ipc::SendResult {
                msg_uuid: uuid,
                local_id: local_id.max(0) as u64,
            })
        }
    }

    fn finish_send(&self, uuid: &str, sent: bool) -> anyhow::Result<()> {
        let msg = {
            let db = self.db.lock().unwrap();
            db.update_message_status(uuid, if sent { "Sent" } else { "Pending" })?;
            db.get_message(uuid)?
        };
        if let Some(m) = msg {
            if let Ok(dto) = self.message_proto(&m) {
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::MessageUpdated(ipc::MessageUpdatedEvent {
                        message: Some(dto),
                    })),
                });
            }
        }
        Ok(())
    }

    async fn transmit(
        &self,
        msg_uuid: &str,
        conv_id: &str,
        target: TargetType,
        target_id: &str,
        epoch: u64,
        wire: &[u8],
    ) -> bool {
        let online = self.connection_state() == "online";
        if let Some(net) = self.net_handle().await {
            if online {
                let env = ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::SendCipherMessage(SendCipherMessage {
                        msg_uuid: msg_uuid.to_string(),
                        target_type: target as i32,
                        target_id: target_id.to_string(),
                        group_epoch: epoch,
                        ciphertext_payload: wire.to_vec(),
                        sender_timestamp_ms: now_ms(),
                    })),
                };
                if net.fire(env).await.is_ok() {
                    return true;
                }
            }
        }
        let _ = self.db.lock().unwrap().add_outbox(
            msg_uuid,
            conv_id,
            target as i32,
            target_id,
            epoch,
            wire,
        );
        false
    }

    async fn seal_direct(
        &self,
        acc: &Account,
        peer_id: &str,
        msg_uuid: &str,
        payload: &ContentPayload,
    ) -> anyhow::Result<(Vec<u8>, DoubleRatchetSession)> {
        let plaintext = serde_json::to_vec(payload)?;
        let mut header = None;
        let loaded_session = { self.db.lock().unwrap().load_ratchet_session(peer_id)? };
        let mut session = match loaded_session {
            Some(s) => s,
            None => {
                let bundle = self.fetch_bundle(peer_id).await?;
                let init = x3dh::x3dh_initiate(&acc.identity, &bundle)?;
                header = Some(PreKeyHeader {
                    sender_ik_dh_pub: acc.identity.dh_public,
                    ephemeral_pub: init.ephemeral_pub,
                    spk_id: init.used_spk_id,
                    opk_id: init.used_opk_id,
                });
                DoubleRatchetSession::init_alice(
                    init.root_key,
                    bundle.spk_pub,
                    init.associated_data,
                )?
            }
        };
        let ratchet_msg = session.encrypt(&plaintext, msg_uuid.as_bytes())?;
        let wire = DirectWire {
            prekey_header: header,
            ratchet_msg,
        };
        Ok((serde_json::to_vec(&wire)?, session))
    }

    async fn send_direct_payload(
        self: &Arc<Self>,
        peer_id: &str,
        payload: &ContentPayload,
    ) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        let uuid = Uuid::new_v4().to_string();
        let _guard = self.crypto_lock.lock().await;
        let (wire, session) = self.seal_direct(&acc, peer_id, &uuid, payload).await?;
        self.db
            .lock()
            .unwrap()
            .save_ratchet_session(peer_id, &session)?;
        drop(_guard);
        let mut delivered = false;
        if let Some(net) = self.net_handle().await {
            delivered = net
                .fire(ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::SendCipherMessage(SendCipherMessage {
                        msg_uuid: uuid.clone(),
                        target_type: TargetType::Direct as i32,
                        target_id: peer_id.to_string(),
                        group_epoch: 0,
                        ciphertext_payload: wire.clone(),
                        sender_timestamp_ms: now_ms(),
                    })),
                })
                .await
                .is_ok()
                && self.connection_state() == "online";
        }
        if !delivered {
            self.db.lock().unwrap().add_outbox(
                &uuid,
                "control",
                TargetType::Direct as i32,
                peer_id,
                0,
                &wire,
            )?;
        }
        Ok(())
    }

    fn seal_group(
        &self,
        acc: &Account,
        group_id: &str,
        payload: &ContentPayload,
    ) -> anyhow::Result<(Vec<u8>, SenderKeyState)> {
        let mut sk = self
            .db
            .lock()
            .unwrap()
            .load_my_sender_key(group_id)?
            .ok_or_else(|| anyhow::anyhow!("群组发送密钥尚未就绪"))?;
        let state = self
            .db
            .lock()
            .unwrap()
            .load_group_state(group_id)?
            .ok_or_else(|| anyhow::anyhow!("群组不存在"))?;
        if sk.epoch != state.epoch {
            anyhow::bail!("群组密钥已过期，请稍后重试");
        }
        let plaintext = serde_json::to_vec(payload)?;
        let msg = sk.encrypt(&plaintext)?;
        let wire = GroupWire {
            sender_id: acc.user_id.clone(),
            sender_name: acc.nickname.clone(),
            group_id: group_id.to_string(),
            epoch: state.epoch,
            msg,
        };
        Ok((serde_json::to_vec(&wire)?, sk))
    }

    async fn ensure_my_group_key(self: &Arc<Self>, group_id: &str) -> anyhow::Result<SenderKeyState> {
        let acc = self.require_account()?;
        let (state, existing) = {
            let db = self.db.lock().unwrap();
            (
                db.load_group_state(group_id)?
                    .ok_or_else(|| anyhow::anyhow!("群组不存在"))?,
                db.load_my_sender_key(group_id)?,
            )
        };
        if !state.members.iter().any(|m| m.user_id == acc.user_id) {
            anyhow::bail!("你已不在该群聊中");
        }
        if let Some(sk) = existing {
            if sk.epoch == state.epoch {
                return Ok(sk);
            }
        }
        let sk = SenderKeyState::generate(group_id.to_string(), state.epoch);
        self.db.lock().unwrap().save_my_sender_key(&sk)?;
        let payload = ContentPayload {
            sender_key: Some(sk.distribution_message()),
            nickname: Some(acc.nickname.clone()),
            ..Default::default()
        };
        for m in state.members.iter().filter(|m| m.user_id != acc.user_id) {
            if let Err(e) = self.send_direct_payload(&m.user_id, &payload).await {
                debug_key_dist_failure(&m.user_id, &e);
            }
        }
        Ok(sk)
    }

    // ---- receiving ------------------------------------------------------
    async fn handle_delivery(
        self: &Arc<Self>,
        d: shared_proto::relay::DeliverCipherMessage,
    ) -> anyhow::Result<()> {
        let target_type = TargetType::try_from(d.target_type).unwrap_or(TargetType::Unspecified);
        let exists = { self.db.lock().unwrap().get_message(&d.msg_uuid)?.is_some() };
        if exists {
            self.ack(&[d.msg_uuid.clone()]).await?;
            return Ok(());
        }
        match target_type {
            TargetType::Group => {
                self.handle_group_delivery(d).await?;
            }
            TargetType::Direct => {
                self.handle_direct_delivery(d).await?;
            }
            TargetType::Unspecified => {}
        }
        Ok(())
    }

    fn responder_session(
        &self,
        acc: &Account,
        hdr: &PreKeyHeader,
    ) -> anyhow::Result<DoubleRatchetSession> {
        if hdr.spk_id != acc.spk.spk_id {
            warn!(got = hdr.spk_id, have = acc.spk.spk_id, "SPK mismatch");
        }
        let opk = hdr
            .opk_id
            .and_then(|id| acc.opks.iter().find(|o| o.opk_id == id));
        let (root, ad) = x3dh::x3dh_respond(
            &acc.identity,
            &acc.spk,
            opk,
            &hdr.sender_ik_dh_pub,
            &hdr.ephemeral_pub,
        )?;
        Ok(DoubleRatchetSession::init_bob(
            root,
            acc.spk.secret,
            acc.spk.public,
            ad,
        ))
    }

    async fn handle_direct_delivery(
        self: &Arc<Self>,
        d: shared_proto::relay::DeliverCipherMessage,
    ) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        let wire: DirectWire = serde_json::from_slice(&d.ciphertext_payload)
            .context("malformed DirectWire")?;
        let mut session = {
            let db = self.db.lock().unwrap();
            db.load_ratchet_session(&d.sender_id)?
        };
        let new_session = session.is_none();
        if session.is_none() {
            let hdr = wire
                .prekey_header
                .as_ref()
                .ok_or_else(|| anyhow::anyhow!("missing prekey header for new session"))?;
            session = Some(self.responder_session(&acc, hdr)?);
        }
        let mut session = session.unwrap();
        let plaintext = match session.decrypt(&wire.ratchet_msg, d.msg_uuid.as_bytes()) {
            Ok(p) => p,
            Err(first_err) => {
                // Both peers can open a session simultaneously (e.g. two group
                // members distributing Sender Keys at the same moment). In that
                // case each side holds an initiator-only session and cannot
                // decrypt the other's prekey message. Fall back to rebuilding a
                // responder session from the authenticated prekey header, but
                // only accept it if decryption actually succeeds.
                let known_ik = {
                    let db = self.db.lock().unwrap();
                    db.get_contact(&d.sender_id)?.map(|c| c.ik_dh_pub)
                };
                let rebuilt = wire.prekey_header.as_ref().and_then(|hdr| {
                    let matches_contact = known_ik
                        .as_ref()
                        .map(|k| k.as_slice() == hdr.sender_ik_dh_pub.as_slice())
                        .unwrap_or(true);
                    if !matches_contact {
                        return None;
                    }
                    self.responder_session(&acc, hdr).ok()
                });
                match rebuilt {
                    Some(mut alt) => match alt.decrypt(&wire.ratchet_msg, d.msg_uuid.as_bytes()) {
                        Ok(p) => {
                            tracing::debug!(sender = %d.sender_id, "ratchet session rebuilt after simultaneous init");
                            session = alt;
                            p
                        }
                        Err(e) => {
                            warn!(error = %e, first = %first_err, sender = %d.sender_id, "ratchet decrypt failed");
                            self.ack(&[d.msg_uuid.clone()]).await?;
                            anyhow::bail!("decrypt failed: {e}");
                        }
                    },
                    None => {
                        warn!(error = %first_err, sender = %d.sender_id, "ratchet decrypt failed");
                        self.ack(&[d.msg_uuid.clone()]).await?;
                        anyhow::bail!("decrypt failed: {first_err}");
                    }
                }
            }
        };
        let payload: ContentPayload =
            serde_json::from_slice(&plaintext).context("malformed ContentPayload")?;

        self.apply_control_payload(&acc, &d.sender_id, &payload).await?;

        if payload.sender_key.is_some()
            || payload.group_state.is_some()
            || payload.request_sender_key.is_some()
            || payload.revoke.is_some()
        {
            self.db
                .lock()
                .unwrap()
                .save_ratchet_session(&d.sender_id, &session)?;
            self.ack(&[d.msg_uuid.clone()]).await?;
            return Ok(());
        }

        let conv_id = format!("direct:{}", d.sender_id);
        let sender_name = payload
            .nickname
            .clone()
            .unwrap_or_else(|| self.display_name(&d.sender_id));
        {
            let db = self.db.lock().unwrap();
            db.upsert_profile(&d.sender_id, &sender_name, None)?;
            db.ensure_conversation(&conv_id, "direct", &d.sender_id, &sender_name)?;
        }

        let (msg_type, attachment_id) = if let Some(att) = &payload.attachment {
            let record = self.attachment_from_descriptor(att, &d.msg_uuid, &conv_id, false);
            self.db.lock().unwrap().insert_attachment(&record)?;
            (
                if att.is_image { "Image" } else { "File" }.to_string(),
                Some(record.attachment_id),
            )
        } else {
            ("Text".to_string(), None)
        };

        let at_me = payload.at_all
            || payload.mentions.iter().any(|m| m == &acc.user_id);
        let msg = StoredMessage {
            local_id: 0,
            msg_uuid: d.msg_uuid.clone(),
            conv_id: conv_id.clone(),
            sender_id: d.sender_id.clone(),
            sender_name: sender_name.clone(),
            msg_type,
            content_json: serde_json::to_string(&payload)?,
            reply_to_msg_uuid: payload.reply_to.clone(),
            send_status: "Received".into(),
            created_at_ms: d.sender_timestamp_ms.max(1),
            is_revoked: false,
            attachment_id: attachment_id.clone(),
        };
        let preview = payload.preview();
        let local_id = self.db.lock().unwrap().commit_message_and_ratchet(
            &d.sender_id,
            &session,
            &msg,
            &preview,
            true,
            at_me,
        )?;
        let _ = new_session;
        self.ack(&[d.msg_uuid.clone()]).await?;

        self.publish_incoming(&msg, local_id, &conv_id);
        if let Some(aid) = attachment_id {
            self.spawn_download(&aid);
        }
        Ok(())
    }

    async fn handle_group_delivery(
        self: &Arc<Self>,
        d: shared_proto::relay::DeliverCipherMessage,
    ) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        let wire: GroupWire =
            serde_json::from_slice(&d.ciphertext_payload).context("malformed GroupWire")?;
        if self.db.lock().unwrap().is_group_left(&wire.group_id)? {
            self.ack(&[d.msg_uuid.clone()]).await?;
            return Ok(());
        }
        let mut state = { self.db.lock().unwrap().load_group_state(&wire.group_id)? };
        if state.is_none() || state.as_ref().is_some_and(|s| wire.epoch > s.epoch) {
            self.fetch_and_apply_group_chain(&wire.group_id).await?;
            state = self.db.lock().unwrap().load_group_state(&wire.group_id)?;
        }
        let state = match state {
            Some(s) => s,
            None => {
                self.ack(&[d.msg_uuid.clone()]).await?;
                anyhow::bail!("unknown group {}", wire.group_id);
            }
        };
        if wire.epoch < state.epoch {
            self.ack(&[d.msg_uuid.clone()]).await?;
            return Ok(());
        }
        if wire.epoch > state.epoch {
            self.ack(&[d.msg_uuid.clone()]).await?;
            anyhow::bail!(
                "group epoch {} ahead of local state {}",
                wire.epoch,
                state.epoch
            );
        }

        let mut record = self
            .db
            .lock()
            .unwrap()
            .load_peer_sender_key(&wire.group_id, &wire.sender_id)?;
        let mut record = match record.take() {
            Some(r) => r,
            None => {
                // Persist before ACK so the first group message survives the
                // sender-key distribution race (and an app restart).
                let pending = PendingGroupDelivery::from_delivery(&d);
                let blob = serde_json::to_vec(&pending)?;
                self.db.lock().unwrap().add_pending_group(
                    &wire.group_id,
                    &wire.sender_id,
                    &d.msg_uuid,
                    &blob,
                )?;
                // Ask the sender to re-deliver its SenderKey distribution.
                let req = ContentPayload {
                    request_sender_key: Some(wire.group_id.clone()),
                    ..Default::default()
                };
                let _ = self.send_direct_payload(&wire.sender_id, &req).await;
                self.ack(&[d.msg_uuid.clone()]).await?;
                self.toast("群密钥缺失，已请求重新分发并暂存该消息", 0);
                return Ok(());
            }
        };
        let plaintext = match record.decrypt(&wire.msg) {
            Ok(p) => p,
            Err(e) => {
                warn!(error = %e, "group decrypt failed");
                self.ack(&[d.msg_uuid.clone()]).await?;
                anyhow::bail!("group decrypt failed");
            }
        };
        let payload: ContentPayload = serde_json::from_slice(&plaintext)?;
        self.apply_control_payload(&acc, &wire.sender_id, &payload).await?;

        if payload.sender_key.is_some()
            || payload.group_state.is_some()
            || payload.request_sender_key.is_some()
            || payload.revoke.is_some()
        {
            self.db
                .lock()
                .unwrap()
                .save_peer_sender_key(&record)?;
            self.ack(&[d.msg_uuid.clone()]).await?;
            return Ok(());
        }

        let conv_id = format!("group:{}", wire.group_id);
        let sender_name = if wire.sender_name.is_empty() {
            self.display_name(&wire.sender_id)
        } else {
            wire.sender_name.clone()
        };
        let (msg_type, attachment_id) = if let Some(att) = &payload.attachment {
            let rec = self.attachment_from_descriptor(att, &d.msg_uuid, &conv_id, false);
            self.db.lock().unwrap().insert_attachment(&rec)?;
            (
                if att.is_image { "Image" } else { "File" }.to_string(),
                Some(rec.attachment_id),
            )
        } else {
            ("Text".to_string(), None)
        };
        let at_me = payload.at_all
            || payload.mentions.iter().any(|m| m == &acc.user_id);
        let msg = StoredMessage {
            local_id: 0,
            msg_uuid: d.msg_uuid.clone(),
            conv_id: conv_id.clone(),
            sender_id: wire.sender_id.clone(),
            sender_name,
            msg_type,
            content_json: serde_json::to_string(&payload)?,
            reply_to_msg_uuid: payload.reply_to.clone(),
            send_status: "Received".into(),
            created_at_ms: d.sender_timestamp_ms.max(1),
            is_revoked: false,
            attachment_id: attachment_id.clone(),
        };
        let preview = payload.preview();
        let local_id = self
            .db
            .lock()
            .unwrap()
            .commit_group_message(Some(&record), &msg, &preview, true, at_me)?;
        self.ack(&[d.msg_uuid.clone()]).await?;
        self.publish_incoming(&msg, local_id, &conv_id);
        if let Some(aid) = attachment_id {
            self.spawn_download(&aid);
        }
        Ok(())
    }

    async fn apply_control_payload(
        self: &Arc<Self>,
        acc: &Account,
        sender_id: &str,
        payload: &ContentPayload,
    ) -> anyhow::Result<()> {
        if let Some(nick) = &payload.nickname {
            self.db.lock().unwrap().upsert_profile(sender_id, nick, None)?;
        }
        if let Some(dist) = &payload.sender_key {
            if dist.epoch > 0 {
                let (state_epoch, existing) = {
                    let db = self.db.lock().unwrap();
                    (
                        db.load_group_state(&dist.group_id)?
                            .map(|s| s.epoch)
                            .unwrap_or(0),
                        db.load_peer_sender_key(&dist.group_id, sender_id)?,
                    )
                };
                let stale_state = dist.epoch < state_epoch;
                let stale_record = existing
                    .as_ref()
                    .map(|r| {
                        r.epoch > dist.epoch
                            || (r.epoch == dist.epoch && r.iteration > dist.iteration)
                    })
                    .unwrap_or(false);
                if stale_state || stale_record {
                    tracing::debug!(
                        group = %dist.group_id,
                        sender = %sender_id,
                        "ignored stale SenderKey distribution"
                    );
                } else {
                    let rec =
                        SenderKeyRecord::from_distribution(sender_id.to_string(), dist.clone());
                    self.db.lock().unwrap().save_peer_sender_key(&rec)?;

                    // Replay any ciphertext that arrived before this distribution.
                    let deferred = self
                        .db
                        .lock()
                        .unwrap()
                        .take_pending_group(&dist.group_id, sender_id)?;
                    for (msg_uuid, blob) in deferred {
                        match serde_json::from_slice::<PendingGroupDelivery>(&blob) {
                            Ok(pending) => {
                                let d = pending.into_delivery();
                                if let Err(e) = Box::pin(self.handle_group_delivery(d)).await {
                                    warn!(msg_uuid = %msg_uuid, error = %e, "deferred group message replay failed");
                                }
                            }
                            Err(e) => {
                                warn!(msg_uuid = %msg_uuid, error = %e, "corrupt pending group payload");
                            }
                        }
                    }
                }
            }
        }
        if let Some(group_id) = &payload.request_sender_key {
            let my_key = { self.db.lock().unwrap().load_my_sender_key(group_id)? };
            if let Some(sk) = my_key {
                let resp = ContentPayload {
                    sender_key: Some(sk.initial_distribution_message()),
                    nickname: Some(acc.nickname.clone()),
                    ..Default::default()
                };
                if let Err(e) = self.send_direct_payload(sender_id, &resp).await {
                    warn!(peer = %sender_id, error = %e, "failed to resend sender key");
                }
            }
        }
        if let Some(group_id) = &payload.leave_group {
            let state = { self.db.lock().unwrap().load_group_state(group_id)? };
            if let Some(st) = state {
                if st.members.iter().any(|m| m.user_id == sender_id) {
                    let _ = self
                        .mutate_group_members(&st, |members| {
                            members.retain(|m| m.user_id != sender_id);
                        })
                        .await;
                }
            }
        }
        if let Some(group_id) = &payload.dissolve_group {
            let is_owner = {
                self.db
                    .lock()
                    .unwrap()
                    .load_group_state(group_id)?
                    .map(|st| {
                        st.members.iter().any(|m| {
                            m.user_id == sender_id && matches!(m.role, GroupRole::Owner)
                        })
                    })
                    .unwrap_or(false)
            };
            if is_owner {
                let _ = self.remove_group_locally(group_id).await;
            } else {
                warn!(
                    group = %group_id,
                    sender = %sender_id,
                    "ignored dissolve_group from non-owner"
                );
            }
        }
        Ok(())
    }

    fn publish_incoming(&self, msg: &StoredMessage, local_id: i64, conv_id: &str) {
        let mut m = msg.clone();
        m.local_id = local_id;
        if let Ok(dto) = self.message_proto(&m) {
            let conv = self.build_conversation(conv_id).ok();
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::IncomingMessage(
                    ipc::IncomingMessageEvent {
                        message: Some(dto),
                        conversation: conv,
                    },
                )),
            });
        }
        if let Ok(c) = self.build_conversation(conv_id) {
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::ConversationChanged(
                    ipc::ConversationChangedEvent {
                        conversation: Some(c),
                    },
                )),
            });
        }
    }

    fn emit_message_updated(&self, msg_uuid: &str) {
        let stored = self.db.lock().unwrap().get_message(msg_uuid).ok().flatten();
        if let Some(m) = stored {
            if let Ok(dto) = self.message_proto(&m) {
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::MessageUpdated(ipc::MessageUpdatedEvent {
                        message: Some(dto),
                    })),
                });
            }
        }
    }

    // ---- message operations --------------------------------------------
    pub fn mark_read(&self, conv_id: &str) -> anyhow::Result<()> {
        self.db.lock().unwrap().mark_conversation_read(conv_id)?;
        let c = self.build_conversation(conv_id)?;
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::ConversationChanged(
                ipc::ConversationChangedEvent {
                    conversation: Some(c),
                },
            )),
        });
        Ok(())
    }

    /// Message recall/revoke has been removed; the IPC entry point is kept so
    /// older clients get a clear error instead of silently succeeding.
    pub async fn revoke(self: &Arc<Self>, _msg_uuid: &str) -> anyhow::Result<()> {
        anyhow::bail!("消息撤回功能已移除")
    }

    pub fn delete_messages(&self, conv_id: &str, uuids: &[String]) -> anyhow::Result<()> {
        self.db.lock().unwrap().delete_messages(uuids)?;
        let c = self.build_conversation(conv_id)?;
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::ConversationChanged(
                ipc::ConversationChangedEvent {
                    conversation: Some(c),
                },
            )),
        });
        Ok(())
    }

    pub fn delete_conversation(&self, conv_id: &str) -> anyhow::Result<()> {
        self.db.lock().unwrap().delete_conversation(conv_id)?;
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::ConversationRemoved(
                ipc::ConversationRemovedEvent {
                    conv_id: conv_id.to_string(),
                },
            )),
        });
        Ok(())
    }

    pub fn set_conversation_flags(
        &self,
        conv_id: &str,
        pinned: Option<bool>,
        muted: Option<bool>,
    ) -> anyhow::Result<()> {
        self.db
            .lock()
            .unwrap()
            .set_conversation_flags(conv_id, pinned, muted)?;
        let c = self.build_conversation(conv_id)?;
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::ConversationChanged(
                ipc::ConversationChangedEvent {
                    conversation: Some(c),
                },
            )),
        });
        Ok(())
    }

    pub fn save_draft(&self, conv_id: &str, text: &str) -> anyhow::Result<()> {
        self.db.lock().unwrap().save_draft(conv_id, text)?;
        Ok(())
    }

    // ---- groups ---------------------------------------------------------
    pub async fn create_group(
        self: &Arc<Self>,
        name: &str,
        member_ids: &[String],
    ) -> anyhow::Result<ipc::Group> {
        let acc = self.require_account()?;
        if name.trim().is_empty() {
            anyhow::bail!("群名称不能为空");
        }
        let mut members = vec![GroupMemberEntry {
            user_id: acc.user_id.clone(),
            ik_sign_pub: acc.identity.sign_public,
            role: GroupRole::Owner,
        }];
        for uid in member_ids {
            if uid == &acc.user_id || members.iter().any(|m| &m.user_id == uid) {
                continue;
            }
            let existing_contact = { self.db.lock().unwrap().get_contact(uid)? };
            let contact = match existing_contact {
                Some(c) => c,
                None => {
                    let b = self.fetch_bundle(uid).await?;
                    let c = ContactRecord {
                        user_id: uid.clone(),
                        nickname: String::new(),
                        ik_sign_pub: b.ik_sign_pub.to_vec(),
                        ik_dh_pub: b.ik_dh_pub.to_vec(),
                        ..Default::default()
                    };
                    self.db.lock().unwrap().upsert_contact(&c)?;
                    c
                }
            };
            let mut pk = [0u8; 32];
            if contact.ik_sign_pub.len() != 32 {
                anyhow::bail!("联系人 {uid} 的身份密钥无效");
            }
            pk.copy_from_slice(&contact.ik_sign_pub);
            members.push(GroupMemberEntry {
                user_id: uid.clone(),
                ik_sign_pub: pk,
                role: GroupRole::Member,
            });
        }

        let group_id = Uuid::new_v4().to_string();
        let state = build_group_state(
            &acc,
            &group_id,
            name.trim(),
            "",
            1,
            members,
            None,
        );
        state.verify_snapshot()?;
        self.persist_and_sync_group(&state).await?;
        self.apply_group_side_effects(&state, None, Some("创建了群聊")).await?;
        let group = self.group_proto(&state)?;
        Ok(group)
    }

    pub fn group_detail(&self, group_id: &str) -> anyhow::Result<ipc::Group> {
        let state = self
            .db
            .lock()
            .unwrap()
            .load_group_state(group_id)?
            .ok_or_else(|| anyhow::anyhow!("群组不存在"))?;
        self.group_proto(&state)
    }

    pub fn list_groups(&self) -> anyhow::Result<Vec<ipc::Group>> {
        let states = self.db.lock().unwrap().list_group_states()?;
        let mut out = Vec::new();
        for s in states {
            if let Ok(g) = self.group_proto(&s) {
                out.push(g);
            }
        }
        Ok(out)
    }

    fn group_proto(&self, state: &GroupState) -> anyhow::Result<ipc::Group> {
        let prefs = self.db.lock().unwrap().get_group_prefs(&state.group_id)?;
        let owner_id = state
            .members
            .iter()
            .find(|m| m.role == GroupRole::Owner)
            .map(|m| m.user_id.clone())
            .unwrap_or_default();
        let members = state
            .members
            .iter()
            .map(|m| ipc::Member {
                user_id: m.user_id.clone(),
                nickname: self.display_name(&m.user_id),
                role: match m.role {
                    GroupRole::Owner => "owner",
                    GroupRole::Admin => "admin",
                    GroupRole::Member => "member",
                }
                .into(),
            })
            .collect();
        Ok(ipc::Group {
            group_id: state.group_id.clone(),
            name: state.name.clone(),
            announcement: state.announcement.clone(),
            my_alias: prefs.my_alias,
            epoch: state.epoch,
            members,
            owner_id,
            muted: prefs.muted,
            pinned: prefs.pinned,
        })
    }

    pub async fn update_group(
        self: &Arc<Self>,
        group_id: &str,
        name: Option<&str>,
        announcement: Option<&str>,
        my_alias: Option<&str>,
    ) -> anyhow::Result<ipc::Group> {
        let state = self
            .db
            .lock()
            .unwrap()
            .load_group_state(group_id)?
            .ok_or_else(|| anyhow::anyhow!("群组不存在"))?;
        let mut changed_name = false;
        let mut changed_ann = false;
        let mut new_name = state.name.clone();
        let mut new_ann = state.announcement.clone();
        if let Some(n) = name {
            if !n.trim().is_empty() && n.trim() != state.name {
                new_name = n.trim().to_string();
                changed_name = true;
            }
        }
        if let Some(a) = announcement {
            if a != state.announcement {
                new_ann = a.to_string();
                changed_ann = true;
            }
        }
        if changed_name || changed_ann {
            let new_state = self.rebuild_group_state(&state, new_name, new_ann, state.members.clone()).await?;
            self.persist_and_sync_group(&new_state).await?;
            self.apply_group_side_effects(&new_state, Some(&state), None).await?;
        }
        if let Some(alias) = my_alias {
            let mut prefs = self.db.lock().unwrap().get_group_prefs(group_id)?;
            prefs.my_alias = alias.to_string();
            self.db.lock().unwrap().save_group_prefs(group_id, &prefs)?;
        }
        self.group_detail(group_id)
    }

    async fn rebuild_group_state(
        self: &Arc<Self>,
        prev: &GroupState,
        name: String,
        announcement: String,
        members: Vec<GroupMemberEntry>,
    ) -> anyhow::Result<GroupState> {
        let acc = self.require_account()?;
        let state = build_group_state(
            &acc,
            &prev.group_id,
            &name,
            &announcement,
            prev.epoch + 1,
            members,
            Some(prev),
        );
        GroupState::verify_transition(Some(prev), &state)?;
        Ok(state)
    }

    async fn persist_and_sync_group(&self, state: &GroupState) -> anyhow::Result<()> {
        self.db.lock().unwrap().save_group_state(state)?;
        self.db.lock().unwrap().ensure_conversation(
            &format!("group:{}", state.group_id),
            "group",
            &state.group_id,
            &state.name,
        )?;
        let member_ids: Vec<String> = state.members.iter().map(|m| m.user_id.clone()).collect();
        self.db
            .lock()
            .unwrap()
            .set_conversation_members(&format!("group:{}", state.group_id), &member_ids)?;
        self.db
            .lock()
            .unwrap()
            .set_conversation_title(&format!("group:{}", state.group_id), &state.name)?;
        if let Some(net) = self.net_handle().await {
            let blob = serde_json::to_vec(state)?;
            let _ = net
                .fire(ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::GroupStateSync(GroupStateSync {
                        group_id: state.group_id.clone(),
                        epoch: state.epoch,
                        signed_state_blob: blob,
                    })),
                })
                .await;
        }
        Ok(())
    }

    async fn apply_group_side_effects(
        self: &Arc<Self>,
        state: &GroupState,
        prev: Option<&GroupState>,
        custom: Option<&str>,
    ) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        let conv_id = format!("group:{}", state.group_id);
        let me = acc.user_id.as_str();
        let fresh_epoch = prev.map(|p| p.epoch != state.epoch).unwrap_or(true);

        if fresh_epoch {
            {
                let db = self.db.lock().unwrap();
                db.delete_my_sender_key(&state.group_id)?;
                db.delete_peer_sender_keys_before(&state.group_id, state.epoch)?;
            }
            if !state.members.iter().any(|m| m.user_id == me) {
                let db = self.db.lock().unwrap();
                db.delete_group(&state.group_id)?;
                db.delete_conversation(&conv_id)?;
                drop(db);
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::ConversationRemoved(
                        ipc::ConversationRemovedEvent { conv_id },
                    )),
                });
                self.emit_group_removed(&state.group_id);
                return Ok(());
            }
            // Keys are generated lazily on the first send in the new epoch, so
            // every member distributes exactly when it actually speaks. This
            // avoids two peers opening simultaneous 1:1 sessions just because a
            // group state arrived.
        }

        let system_text = if let Some(text) = custom {
            text.to_string()
        } else if let Some(old) = prev {
            let added: Vec<String> = state
                .members
                .iter()
                .filter(|m| !old.members.iter().any(|o| o.user_id == m.user_id))
                .map(|m| self.display_name(&m.user_id))
                .collect();
            let removed: Vec<String> = old
                .members
                .iter()
                .filter(|o| !state.members.iter().any(|m| m.user_id == o.user_id))
                .map(|o| self.display_name(&o.user_id))
                .collect();
            if !added.is_empty() {
                format!("{} 加入了群聊", added.join("、"))
            } else if !removed.is_empty() {
                format!("{} 被移出群聊", removed.join("、"))
            } else if old.name != state.name {
                format!("群名称已改为“{}”", state.name)
            } else if old.announcement != state.announcement {
                "群公告已更新".to_string()
            } else {
                String::new()
            }
        } else {
            String::new()
        };
        if !system_text.is_empty() {
            self.insert_system_message(&conv_id, &system_text)?;
        }

        let group = self.group_proto(state)?;
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::GroupChanged(ipc::GroupChangedEvent {
                group: Some(group),
            })),
        });
        if let Ok(c) = self.build_conversation(&conv_id) {
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::ConversationChanged(
                    ipc::ConversationChangedEvent {
                        conversation: Some(c),
                    },
                )),
            });
        }
        Ok(())
    }

    fn emit_group_removed(&self, group_id: &str) {
        let _ = group_id;
    }

    fn insert_system_message(&self, conv_id: &str, text: &str) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        let payload = ContentPayload::text(text);
        let msg = StoredMessage {
            msg_uuid: Uuid::new_v4().to_string(),
            conv_id: conv_id.to_string(),
            sender_id: "system".into(),
            sender_name: String::new(),
            msg_type: "System".into(),
            content_json: serde_json::to_string(&payload)?,
            send_status: "Received".into(),
            created_at_ms: now_ms(),
            ..Default::default()
        };
        let id = self.db.lock().unwrap().insert_message(&msg, text, false, false)?;
        let mut m = msg;
        m.local_id = id;
        let _ = acc;
        if let Ok(dto) = self.message_proto(&m) {
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::MessageUpdated(
                    ipc::MessageUpdatedEvent { message: Some(dto) },
                )),
            });
        }
        Ok(())
    }

    pub async fn group_member_op(
        self: &Arc<Self>,
        group_id: &str,
        op: &str,
        member_ids: &[String],
    ) -> anyhow::Result<ipc::Group> {
        let acc = self.require_account()?;
        let state = self
            .db
            .lock()
            .unwrap()
            .load_group_state(group_id)?
            .ok_or_else(|| anyhow::anyhow!("群组不存在"))?;
        let my_role = state
            .members
            .iter()
            .find(|m| m.user_id == acc.user_id)
            .map(|m| m.role.clone())
            .ok_or_else(|| anyhow::anyhow!("你不在该群聊中"))?;

        match op {
            "add" => {
                if my_role == GroupRole::Member {
                    anyhow::bail!("只有群主或管理员可以邀请成员");
                }
                let mut members = state.members.clone();
                for uid in member_ids {
                    if members.iter().any(|m| &m.user_id == uid) {
                        continue;
                    }
                    let pk = self.member_sign_key(uid).await?;
                    members.push(GroupMemberEntry {
                        user_id: uid.clone(),
                        ik_sign_pub: pk,
                        role: GroupRole::Member,
                    });
                }
                let new_state = self
                    .rebuild_group_state(&state, state.name.clone(), state.announcement.clone(), members)
                    .await?;
                self.persist_and_sync_group(&new_state).await?;
                self.apply_group_side_effects(&new_state, Some(&state), None).await?;
            }
            "remove" => {
                if my_role == GroupRole::Member {
                    anyhow::bail!("只有群主或管理员可以移除成员");
                }
                if member_ids.iter().any(|u| u == &acc.user_id) {
                    anyhow::bail!("不能移除自己，请使用退群");
                }
                let targets: Vec<&GroupMemberEntry> = state
                    .members
                    .iter()
                    .filter(|m| member_ids.contains(&m.user_id))
                    .collect();
                if targets.iter().any(|m| matches!(m.role, GroupRole::Owner)) {
                    anyhow::bail!("不能移出群主");
                }
                if my_role == GroupRole::Admin
                    && targets
                        .iter()
                        .any(|m| !matches!(m.role, GroupRole::Member))
                {
                    anyhow::bail!("管理员只能移出普通成员");
                }
                let members: Vec<GroupMemberEntry> = state
                    .members
                    .iter()
                    .filter(|m| !member_ids.contains(&m.user_id))
                    .cloned()
                    .collect();
                let new_state = self
                    .rebuild_group_state(&state, state.name.clone(), state.announcement.clone(), members)
                    .await?;
                self.persist_and_sync_group(&new_state).await?;
                self.apply_group_side_effects(&new_state, Some(&state), None).await?;
            }
            "leave" => {
                if my_role == GroupRole::Owner {
                    anyhow::bail!("群主不能退出群聊，请使用解散群聊");
                }
                let snapshot = self.group_proto(&state)?;
                let owner = state
                    .members
                    .iter()
                    .find(|m| m.role == GroupRole::Owner)
                    .map(|m| m.user_id.clone())
                    .unwrap_or_default();
                self.db
                    .lock()
                    .unwrap()
                    .mark_group_left(group_id)?;
                if !owner.is_empty() && owner != acc.user_id {
                    let payload = ContentPayload {
                        leave_group: Some(group_id.to_string()),
                        nickname: Some(acc.nickname.clone()),
                        ..Default::default()
                    };
                    if let Err(e) = self.send_direct_payload(&owner, &payload).await {
                        warn!(peer = %owner, error = %e, "failed to send leave_group notice");
                    }
                }
                self.remove_group_locally(group_id).await?;
                return Ok(snapshot);
            }
            "dissolve" => {
                if my_role != GroupRole::Owner {
                    anyhow::bail!("只有群主可以解散群聊");
                }
                let snapshot = self.group_proto(&state)?;
                let Some(net) = self.net_handle().await else {
                    anyhow::bail!("网络未连接，无法解散群聊");
                };
                let timestamp_ms = now_ms();
                let canonical =
                    shared_proto::signing::dissolve_group_payload(group_id, timestamp_ms);
                let req = DissolveGroupReq {
                    group_id: group_id.to_string(),
                    timestamp_ms,
                    sender_signature: acc.identity.sign(canonical.as_bytes()),
                };
                let resp = net
                    .request(
                        ServerEnvelope {
                            seq_id: 0,
                            payload: Some(server_envelope::Payload::DissolveGroupReq(req)),
                        },
                        Duration::from_secs(15),
                    )
                    .await?;
                match resp.payload {
                    Some(server_envelope::Payload::GroupDissolved(d))
                        if d.group_id == group_id =>
                    {
                        self.remove_group_locally(group_id).await?;
                        return Ok(snapshot);
                    }
                    _ => anyhow::bail!("服务器未确认解散群聊"),
                }
            }
            other => anyhow::bail!("未知的群成员操作: {other}"),
        }
        self.group_detail(group_id)
    }

    async fn handle_group_dissolved(&self, msg: &GroupDissolved) -> anyhow::Result<()> {
        let state = {
            self.db
                .lock()
                .unwrap()
                .load_group_state(&msg.group_id)?
        };
        let Some(state) = state else { return Ok(()) };
        let owner = state
            .members
            .iter()
            .find(|m| {
                m.user_id == msg.sender_id && matches!(m.role, GroupRole::Owner)
            });
        let Some(owner) = owner else {
            warn!(
                group = %msg.group_id,
                sender = %msg.sender_id,
                "ignored GroupDissolved from non-owner"
            );
            return Ok(());
        };
        let canonical =
            shared_proto::signing::dissolve_group_payload(&msg.group_id, msg.dissolved_at_ms);
        if verify_identity_signature(
            &owner.ik_sign_pub,
            canonical.as_bytes(),
            &msg.sender_signature,
        )
        .is_err()
        {
            warn!(group = %msg.group_id, "ignored GroupDissolved with invalid signature");
            return Ok(());
        }
        self.remove_group_locally(&msg.group_id).await?;
        Ok(())
    }

    async fn member_sign_key(&self, user_id: &str) -> anyhow::Result<[u8; 32]> {
        if let Some(c) = self.db.lock().unwrap().get_contact(user_id)? {
            if c.ik_sign_pub.len() == 32 {
                let mut pk = [0u8; 32];
                pk.copy_from_slice(&c.ik_sign_pub);
                return Ok(pk);
            }
        }
        let b = self.fetch_bundle(user_id).await?;
        Ok(b.ik_sign_pub)
    }

    async fn mutate_group_members<F>(
        self: &Arc<Self>,
        prev: &GroupState,
        mutate: F,
    ) -> anyhow::Result<()>
    where
        F: FnOnce(&mut Vec<GroupMemberEntry>),
    {
        let mut members = prev.members.clone();
        mutate(&mut members);
        let new_state = self
            .rebuild_group_state(prev, prev.name.clone(), prev.announcement.clone(), members)
            .await?;
        self.persist_and_sync_group(&new_state).await?;
        self.apply_group_side_effects(&new_state, Some(prev), None).await?;
        Ok(())
    }

    async fn remove_group_locally(&self, group_id: &str) -> anyhow::Result<()> {
        let conv_id = format!("group:{group_id}");
        {
            let db = self.db.lock().unwrap();
            db.delete_group(group_id)?;
            db.delete_conversation(&conv_id)?;
        }
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::ConversationRemoved(
                ipc::ConversationRemovedEvent {
                    conv_id: conv_id.clone(),
                },
            )),
        });
        Ok(())
    }

    async fn handle_group_state_push(self: &Arc<Self>, sync: GroupStateSync) -> anyhow::Result<()> {
        if self.db.lock().unwrap().is_group_left(&sync.group_id)? {
            return Ok(());
        }
        let local_epoch = self
            .db
            .lock()
            .unwrap()
            .load_group_state(&sync.group_id)?
            .map(|s| s.epoch)
            .unwrap_or(0);
        if local_epoch >= sync.epoch {
            return Ok(());
        }
        self.fetch_and_apply_group_chain(&sync.group_id).await
    }

    async fn fetch_and_apply_group_chain(self: &Arc<Self>, group_id: &str) -> anyhow::Result<()> {
        let Some(net) = self.net_handle().await else {
            anyhow::bail!("network offline");
        };
        let resp = net
            .request(
                ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::GroupStateFetchReq(
                        GroupStateFetchReq {
                            group_id: group_id.to_string(),
                        },
                    )),
                },
                Duration::from_secs(15),
            )
            .await?;
        let chain = match resp.payload {
            Some(server_envelope::Payload::GroupStateFetchResp(r)) if r.found => {
                if r.chain.is_empty() {
                    vec![r.signed_state_blob]
                } else {
                    r.chain
                }
            }
            _ => anyhow::bail!("服务器上没有群组 {group_id} 的状态"),
        };
        self.apply_group_chain(group_id, &chain).await
    }

    async fn apply_group_chain(
        self: &Arc<Self>,
        group_id: &str,
        blobs: &[Vec<u8>],
    ) -> anyhow::Result<()> {
        let mut prev = self.db.lock().unwrap().load_group_state(group_id)?;
        let start_epoch = prev.as_ref().map(|p| p.epoch).unwrap_or(0);
        let mut latest = prev.clone();

        for blob in blobs {
            let state: GroupState = serde_json::from_slice(blob)?;
            if state.group_id != group_id {
                anyhow::bail!("group id mismatch in state chain");
            }
            if state.epoch <= start_epoch {
                continue;
            }
            if state.epoch != prev.as_ref().map(|p| p.epoch).unwrap_or(0) + 1 {
                anyhow::bail!("group state chain has a gap at epoch {}", state.epoch);
            }
            GroupState::verify_transition(prev.as_ref(), &state)?;
            self.db.lock().unwrap().save_group_state(&state)?;
            self.db.lock().unwrap().ensure_conversation(
                &format!("group:{group_id}"),
                "group",
                group_id,
                &state.name,
            )?;
            let member_ids: Vec<String> = state.members.iter().map(|m| m.user_id.clone()).collect();
            self.db
                .lock()
                .unwrap()
                .set_conversation_members(&format!("group:{group_id}"), &member_ids)?;
            self.db
                .lock()
                .unwrap()
                .set_conversation_title(&format!("group:{group_id}"), &state.name)?;
            prev = Some(state.clone());
            latest = Some(state);
        }

        if let Some(state) = latest {
            if state.epoch > start_epoch {
                let old = if start_epoch > 0 {
                    // Reconstructing the immediate previous state is unnecessary for
                    // side effects; pass None so the latest snapshot drives rotation.
                    None
                } else {
                    None
                };
                self.apply_group_side_effects(&state, old, None).await?;
            }
        }
        Ok(())
    }

    async fn sync_groups(self: &Arc<Self>) -> anyhow::Result<()> {
        let Some(net) = self.net_handle().await else {
            return Ok(());
        };
        let resp = net
            .request(
                ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::ListGroupsReq(ListGroupsReq {})),
                },
                Duration::from_secs(12),
            )
            .await?;
        let ids = match resp.payload {
            Some(server_envelope::Payload::ListGroupsResp(r)) => r.group_ids,
            _ => return Ok(()),
        };
        for gid in ids {
            if self.db.lock().unwrap().is_group_left(&gid)? {
                continue;
            }
            if let Err(e) = self.fetch_and_apply_group_chain(&gid).await {
                warn!(group = %gid, error = %e, "group state sync failed");
            }
        }
        Ok(())
    }

    // ---- attachments ----------------------------------------------------
    pub async fn send_attachment(
        self: &Arc<Self>,
        req: &ipc::SendAttachment,
    ) -> anyhow::Result<ipc::SendResult> {
        let acc = self.require_account()?;
        let path = PathBuf::from(&req.path);
        if !path.is_file() {
            anyhow::bail!("文件不存在");
        }
        let meta = std::fs::metadata(&path)?;
        if meta.len() == 0 {
            anyhow::bail!("不能发送空文件");
        }
        let conv = self.ensure_conversation_for_send(&req.conv_id)?;
        let file_name = path
            .file_name()
            .map(|s| s.to_string_lossy().to_string())
            .unwrap_or_else(|| "file".into());
        let sha = if meta.len() < 16 * 1024 * 1024 {
            let p = path.clone();
            tokio::task::spawn_blocking(move || attachments::sha256_file(&p)).await??
        } else {
            // Large files (up to 3GB+) are hashed asynchronously in run_upload so the chat card appears immediately.
            String::new()
        };
        let uuid = Uuid::new_v4().to_string();
        let attachment_id = Uuid::new_v4().to_string();
        let mut stored_local_path = path.clone();
        let temp_dir = std::env::temp_dir();
        let canon_temp = std::fs::canonicalize(&temp_dir).unwrap_or_else(|_| temp_dir.clone());
        let canon_path = std::fs::canonicalize(&path).unwrap_or_else(|_| path.clone());
        let in_temp = path.starts_with(&temp_dir) || canon_path.starts_with(&canon_temp);
        let should_copy_image = req.kind == "image" && meta.len() <= 50 * 1024 * 1024;
        if in_temp || should_copy_image {
            let files_dir = self.chat_files_dir();
            if std::fs::create_dir_all(&files_dir).is_ok() {
                let safe_name = sanitize_file_name(&file_name);
                let dst = files_dir.join(format!("{}_{}", &attachment_id[..8], safe_name));
                if canon_path == std::fs::canonicalize(&dst).unwrap_or_else(|_| dst.clone()) {
                    stored_local_path = dst;
                } else if std::fs::copy(&path, &dst).is_ok() {
                    stored_local_path = dst;
                }
            }
        }
        let mut stored_thumb_path = req.thumb_path.clone();
        if !req.thumb_path.is_empty() {
            let tpath = PathBuf::from(&req.thumb_path);
            let canon_tpath = std::fs::canonicalize(&tpath).unwrap_or_else(|_| tpath.clone());
            if tpath.is_file() && (tpath.starts_with(&temp_dir) || canon_tpath.starts_with(&canon_temp)) {
                let thumbs_dir = self.chat_files_dir().join("thumbs");
                if std::fs::create_dir_all(&thumbs_dir).is_ok() {
                    let dst = thumbs_dir.join(format!("{attachment_id}.png"));
                    if std::fs::copy(&tpath, &dst).is_ok() {
                        stored_thumb_path = dst.to_string_lossy().into_owned();
                    }
                }
            }
        }
        let file_uuid = derive_file_uuid(&attachment_id);
        let chunk_sz = recommended_chunk_size(meta.len());
        let header = FileCryptoHeader::generate(file_uuid, meta.len(), chunk_sz);
        let is_image = req.kind == "image";

        let record = AttachmentRecord {
            attachment_id: attachment_id.clone(),
            msg_uuid: uuid.clone(),
            conv_id: conv.conv_id.clone(),
            blob_id: String::new(),
            upload_id: String::new(),
            file_name: file_name.clone(),
            file_size: meta.len(),
            mime_type: if req.kind == "image" {
                attachments::mime_for_name(&file_name)
            } else {
                attachments::mime_for_name(&file_name)
            },
            file_key: header.file_key,
            base_nonce: header.base_nonce,
            chunk_size: header.chunk_size,
            total_chunks: chunk_count(meta.len(), header.chunk_size),
            plaintext_sha256: sha,
            local_path: stored_local_path.to_string_lossy().into_owned(),
            thumb_path: stored_thumb_path,
            thumb_blob_id: String::new(),
            thumb_file_key: None,
            thumb_base_nonce: None,
            thumb_size: 0,
            width: req.width,
            height: req.height,
            is_image,
            transfer_state: "Pending".into(),
            transferred_bytes: 0,
            chunk_bitmap: vec![0u8; bitmap_len(chunk_count(meta.len(), header.chunk_size))],
            is_mine: true,
            error: String::new(),
            created_at_ms: now_ms(),
        };

        let payload = ContentPayload {
            text: req.caption.clone(),
            mentions: Vec::new(),
            nickname: Some(acc.nickname.clone()),
            sent_at_ms: now_ms(),
            attachment: Some(AttachmentDescriptor {
                attachment_id: attachment_id.clone(),
                blob_id: String::new(),
                file_name,
                file_size: meta.len(),
                mime_type: record.mime_type.clone(),
                plaintext_sha256: record.plaintext_sha256.clone(),
                file_key_hex: hex::encode(record.file_key),
                base_nonce_hex: hex::encode(record.base_nonce),
                chunk_size: record.chunk_size,
                total_chunks: record.total_chunks,
                is_image,
                width: req.width,
                height: req.height,
                ..Default::default()
            }),
            ..Default::default()
        };
        let msg = StoredMessage {
            msg_uuid: uuid.clone(),
            conv_id: conv.conv_id.clone(),
            sender_id: acc.user_id.clone(),
            sender_name: acc.nickname.clone(),
            msg_type: if is_image { "Image".into() } else { "File".into() },
            content_json: serde_json::to_string(&payload)?,
            send_status: "Pending".into(),
            created_at_ms: now_ms(),
            attachment_id: Some(attachment_id.clone()),
            ..Default::default()
        };
        {
            let db = self.db.lock().unwrap();
            db.insert_attachment(&record)?;
            db.insert_message(&msg, &payload.preview(), false, false)?;
        }
        let stored = { self.db.lock().unwrap().get_message(&msg.msg_uuid)? };
        if let Some(stored) = stored {
            if let Ok(dto) = self.message_proto(&stored) {
                self.emit(ipc::CoreEvent {
                    kind: Some(ipc::core_event::Kind::MessageUpdated(
                        ipc::MessageUpdatedEvent { message: Some(dto) },
                    )),
                });
            }
        }
        self.spawn_upload(&attachment_id);
        if let Ok(c) = self.build_conversation(&conv.conv_id) {
            self.emit(ipc::CoreEvent {
                kind: Some(ipc::core_event::Kind::ConversationChanged(
                    ipc::ConversationChangedEvent {
                        conversation: Some(c),
                    },
                )),
            });
        }
        Ok(ipc::SendResult {
            msg_uuid: uuid,
            local_id: 0,
        })
    }

    fn attachment_from_descriptor(
        &self,
        d: &AttachmentDescriptor,
        msg_uuid: &str,
        conv_id: &str,
        is_mine: bool,
    ) -> AttachmentRecord {
        let mut file_key = [0u8; 32];
        if let Ok(b) = hex::decode(&d.file_key_hex) {
            if b.len() == 32 {
                file_key.copy_from_slice(&b);
            }
        }
        let mut base_nonce = [0u8; 12];
        if let Ok(b) = hex::decode(&d.base_nonce_hex) {
            if b.len() == 12 {
                base_nonce.copy_from_slice(&b);
            }
        }
        let thumb_key = hex::decode(&d.thumb_file_key_hex).ok().and_then(|b| {
            if b.len() == 32 {
                let mut a = [0u8; 32];
                a.copy_from_slice(&b);
                Some(a)
            } else {
                None
            }
        });
        let thumb_nonce = hex::decode(&d.thumb_base_nonce_hex).ok().and_then(|b| {
            if b.len() == 12 {
                let mut a = [0u8; 12];
                a.copy_from_slice(&b);
                Some(a)
            } else {
                None
            }
        });
        AttachmentRecord {
            attachment_id: if d.attachment_id.is_empty() {
                Uuid::new_v4().to_string()
            } else {
                d.attachment_id.clone()
            },
            msg_uuid: msg_uuid.to_string(),
            conv_id: conv_id.to_string(),
            blob_id: d.blob_id.clone(),
            upload_id: String::new(),
            file_name: d.file_name.clone(),
            file_size: d.file_size,
            mime_type: d.mime_type.clone(),
            file_key,
            base_nonce,
            chunk_size: d.chunk_size.max(1),
            total_chunks: d.total_chunks.max(1),
            plaintext_sha256: d.plaintext_sha256.clone(),
            local_path: String::new(),
            thumb_path: String::new(),
            thumb_blob_id: d.thumb_blob_id.clone(),
            thumb_file_key: thumb_key,
            thumb_base_nonce: thumb_nonce,
            thumb_size: d.thumb_size,
            width: d.width,
            height: d.height,
            is_image: d.is_image,
            transfer_state: if is_mine { "Pending" } else { "Active" }.into(),
            transferred_bytes: 0,
            chunk_bitmap: vec![0u8; bitmap_len(d.total_chunks.max(1))],
            is_mine,
            error: String::new(),
            created_at_ms: now_ms(),
        }
    }

    fn spawn_upload(self: &Arc<Self>, attachment_id: &str) {
        let core = self.clone();
        let aid = attachment_id.to_string();
        let aid_key = aid.clone();
        let handle = tokio::spawn(async move {
            let runner = core.clone();
            if let Err(e) = runner.run_upload(&aid).await {
                warn!(error = %e, attachment = %aid, "upload failed");
                let (transferred, total) = {
                    let db = core.db.lock().unwrap();
                    let _ = db.update_attachment_state(&aid, "Failed", &e.to_string());
                    db.get_attachment(&aid)
                        .ok()
                        .flatten()
                        .map(|a| (a.transferred_bytes, a.file_size))
                        .unwrap_or((0, 0))
                };
                core.emit_transfer(&aid, transferred, total, "Failed", &e.to_string());
            }
        });
        let mut tasks = self.transfer_tasks.lock().unwrap();
        if let Some(prev) = tasks.insert(aid_key, handle.abort_handle()) {
            prev.abort();
        }
    }

    fn spawn_download(self: &Arc<Self>, attachment_id: &str) {
        let core = self.clone();
        let aid = attachment_id.to_string();
        let aid_key = aid.clone();
        let handle = tokio::spawn(async move {
            let runner = core.clone();
            if let Err(e) = runner.run_download(&aid).await {
                warn!(error = %e, attachment = %aid, "download failed");
                let (transferred, total) = {
                    let db = core.db.lock().unwrap();
                    let _ = db.update_attachment_state(&aid, "Failed", &e.to_string());
                    db.get_attachment(&aid)
                        .ok()
                        .flatten()
                        .map(|a| (a.transferred_bytes, a.file_size))
                        .unwrap_or((0, 0))
                };
                core.emit_transfer(&aid, transferred, total, "Failed", &e.to_string());
            }
        });
        let mut tasks = self.transfer_tasks.lock().unwrap();
        if let Some(prev) = tasks.insert(aid_key, handle.abort_handle()) {
            prev.abort();
        }
    }

    async fn run_upload(self: Arc<Self>, attachment_id: &str) -> anyhow::Result<()> {
        let record = self
            .db
            .lock()
            .unwrap()
            .get_attachment(attachment_id)?
            .ok_or_else(|| anyhow::anyhow!("附件不存在"))?;
        if record.transfer_state == "Cancelled" || !record.is_mine {
            return Ok(());
        }
        let addr = self.server_addr()?;
        let cfg = self.tls_cfg();
        let mut client = HttpsClient::connect(&addr, cfg.clone()).await?;
        let acc = self.require_account()?;

        self.db
            .lock()
            .unwrap()
            .update_attachment_state(attachment_id, "Active", "")?;
        self.emit_transfer(
            attachment_id,
            record.transferred_bytes,
            record.file_size,
            "Active",
            "",
        );

        let path_for_hash = PathBuf::from(&record.local_path);
        if record.plaintext_sha256.is_empty() && path_for_hash.is_file() {
            self.emit_transfer(attachment_id, 0, record.file_size, "Preparing", "");
            let p_clone = path_for_hash.clone();
            let core_hash = self.clone();
            let aid_hash = attachment_id.to_string();
            let total_hash = record.file_size;
            let sha_opt = tokio::task::spawn_blocking(move || {
                attachments::sha256_file_with_progress(&p_clone, |hashed| {
                    let state = core_hash
                        .db
                        .lock()
                        .unwrap()
                        .get_attachment(&aid_hash)
                        .ok()
                        .flatten()
                        .map(|a| a.transfer_state)
                        .unwrap_or_else(|| "Active".into());
                    core_hash.emit_transfer(&aid_hash, hashed.min(total_hash), total_hash, "Preparing", "");
                    match state.as_str() {
                        "Paused" => TransferDecision::Pause,
                        "Cancelled" => TransferDecision::Cancel,
                        _ => TransferDecision::Continue,
                    }
                })
            })
            .await??;
            let Some(sha) = sha_opt else {
                let state = self
                    .db
                    .lock()
                    .unwrap()
                    .get_attachment(attachment_id)
                    .ok()
                    .flatten()
                    .map(|a| a.transfer_state)
                    .unwrap_or_else(|| "Paused".into());
                let emit_st = if state == "Cancelled" { "Cancelled" } else { "Paused" };
                self.emit_transfer(attachment_id, record.transferred_bytes, record.file_size, emit_st, "");
                client.close();
                return Ok(());
            };
            self.db
                .lock()
                .unwrap()
                .update_attachment_sha256(attachment_id, &sha)?;
            self.emit_transfer(
                attachment_id,
                record.transferred_bytes,
                record.file_size,
                "Active",
                "",
            );
        }

        // Optional thumbnail blob (small, single chunk).
        let mut thumb_blob_id = record.thumb_blob_id.clone();
        let mut thumb_key = record.thumb_file_key;
        let mut thumb_nonce = record.thumb_base_nonce;
        let mut thumb_size = record.thumb_size;
        if record.is_image
            && !record.thumb_path.is_empty()
            && thumb_blob_id.is_empty()
            && Path::new(&record.thumb_path).is_file()
        {
            let thumb_bytes = tokio::fs::read(&record.thumb_path).await?;
            let tsize = thumb_bytes.len() as u64;
            let tuuid = derive_file_uuid(&format!("{attachment_id}:thumb"));
            let theader = FileCryptoHeader::generate(tuuid, tsize, UPLOAD_CHUNK_SIZE);
            let cipher = theader.encrypt_chunk(0, true, &thumb_bytes)?;
            let blob = attachments::put_small_blob(
                &mut client,
                &addr,
                &acc.user_id,
                &cipher,
            )
            .await?;
            self.db.lock().unwrap().update_attachment_thumb(
                attachment_id,
                &blob,
                theader.file_key,
                theader.base_nonce,
                tsize,
            )?;
            thumb_blob_id = blob;
            thumb_key = Some(theader.file_key);
            thumb_nonce = Some(theader.base_nonce);
            thumb_size = tsize;
        }

        let path = PathBuf::from(&record.local_path);
        let bitmap = record.chunk_bitmap.clone();
        let resume_id = if record.upload_id.is_empty() {
            None
        } else {
            Some(record.upload_id.clone())
        };
        let file_uuid = derive_file_uuid(attachment_id);
        let mut header = FileCryptoHeader::generate(file_uuid, record.file_size, UPLOAD_CHUNK_SIZE);
        header.file_key = record.file_key;
        header.base_nonce = record.base_nonce;
        header.chunk_size = record.chunk_size;

        let core_init = self.clone();
        let aid_init = attachment_id.to_string();
        let on_init = move |uid: &str| {
            let db = core_init.db.lock().unwrap();
            let _ = db.update_attachment_blob(&aid_init, "", uid);
        };

        let core = self.clone();
        let aid = attachment_id.to_string();
        let total_size = record.file_size;
        let progress = move |sent: u64, bm: &[u8]| -> TransferDecision {
            let db = core.db.lock().unwrap();
            let _ = db.update_attachment_progress(&aid, sent, Some(bm));
            let state = db
                .get_attachment(&aid)
                .ok()
                .flatten()
                .map(|a| a.transfer_state)
                .unwrap_or_else(|| "Active".into());
            drop(db);
            core.emit_transfer(&aid, sent, total_size, "Active", "");
            match state.as_str() {
                "Paused" => TransferDecision::Pause,
                "Cancelled" => TransferDecision::Cancel,
                _ => TransferDecision::Continue,
            }
        };

        let outcome = attachments::upload_file(
            &mut client,
            cfg.clone(),
            &addr,
            &acc.user_id,
            &path,
            &record.mime_type,
            &header,
            resume_id,
            &bitmap,
            &on_init,
            &progress,
        )
        .await?;

        match outcome {
            UploadOutcome::Completed { blob_id, upload_id } => {
                {
                    let db = self.db.lock().unwrap();
                    db.update_attachment_progress(attachment_id, record.file_size, None)?;
                    db.update_attachment_blob(attachment_id, &blob_id, &upload_id)?;
                    db.update_attachment_state(attachment_id, "Completed", "")?;
                }
                self.emit_transfer(attachment_id, record.file_size, record.file_size, "Completed", "");
                self.send_attachment_message(
                    attachment_id,
                    &blob_id,
                    thumb_blob_id.as_str(),
                    thumb_key,
                    thumb_nonce,
                    thumb_size,
                )
                .await?;
            }
            UploadOutcome::Paused { upload_id } => {
                let transferred = {
                    let db = self.db.lock().unwrap();
                    db.update_attachment_blob(attachment_id, "", &upload_id)?;
                    db.update_attachment_state(attachment_id, "Paused", "")?;
                    db.get_attachment(attachment_id)
                        .ok()
                        .flatten()
                        .map(|a| a.transferred_bytes)
                        .unwrap_or(record.transferred_bytes)
                };
                self.emit_transfer(attachment_id, transferred, record.file_size, "Paused", "");
            }
            UploadOutcome::Cancelled => {
                let transferred = {
                    let db = self.db.lock().unwrap();
                    db.update_attachment_state(attachment_id, "Cancelled", "")?;
                    db.get_attachment(attachment_id)
                        .ok()
                        .flatten()
                        .map(|a| a.transferred_bytes)
                        .unwrap_or(record.transferred_bytes)
                };
                self.emit_transfer(
                    attachment_id,
                    transferred,
                    record.file_size,
                    "Cancelled",
                    "",
                );
            }
        }
        client.close();
        Ok(())
    }

    async fn send_attachment_message(
        self: &Arc<Self>,
        attachment_id: &str,
        blob_id: &str,
        thumb_blob_id: &str,
        thumb_key: Option<[u8; 32]>,
        thumb_nonce: Option<[u8; 12]>,
        thumb_size: u64,
    ) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        let record = self
            .db
            .lock()
            .unwrap()
            .get_attachment(attachment_id)?
            .ok_or_else(|| anyhow::anyhow!("附件不存在"))?;
        let mut msg = self
            .db
            .lock()
            .unwrap()
            .get_message(&record.msg_uuid)?
            .ok_or_else(|| anyhow::anyhow!("消息不存在"))?;
        let conv = self
            .db
            .lock()
            .unwrap()
            .get_conversation(&record.conv_id)?
            .ok_or_else(|| anyhow::anyhow!("会话不存在"))?;
        let mut payload: ContentPayload = serde_json::from_str(&msg.content_json)?;
        if let Some(att) = payload.attachment.as_mut() {
            att.blob_id = blob_id.to_string();
            if !record.plaintext_sha256.is_empty() {
                att.plaintext_sha256 = record.plaintext_sha256.clone();
            }
            att.thumb_blob_id = thumb_blob_id.to_string();
            if let Some(k) = thumb_key {
                att.thumb_file_key_hex = hex::encode(k);
            }
            if let Some(n) = thumb_nonce {
                att.thumb_base_nonce_hex = hex::encode(n);
            }
            att.thumb_size = thumb_size;
            att.attachment_id = record.attachment_id.clone();
        }
        msg.content_json = serde_json::to_string(&payload)?;
        self.db
            .lock()
            .unwrap()
            .update_message_content(&record.msg_uuid, &msg.content_json)?;

        let uuid = record.msg_uuid.clone();
        if conv.conv_type == "group" {
            self.ensure_my_group_key(&conv.peer_id).await?;
            let _guard = self.crypto_lock.lock().await;
            let (wire, sk) = self.seal_group(&acc, &conv.peer_id, &payload)?;
            let updated = self
                .db
                .lock()
                .unwrap()
                .load_my_sender_key(&conv.peer_id)?;
            drop(_guard);
            let _ = updated;
            let sent = self
                .transmit(&uuid, &conv.conv_id, TargetType::Group, &conv.peer_id, sk.epoch, &wire)
                .await;
            self.finish_send(&uuid, sent)?;
        } else {
            let _guard = self.crypto_lock.lock().await;
            let (wire, session) = self.seal_direct(&acc, &conv.peer_id, &uuid, &payload).await?;
            self.db
                .lock()
                .unwrap()
                .save_ratchet_session(&conv.peer_id, &session)?;
            drop(_guard);
            let sent = self
                .transmit(&uuid, &conv.conv_id, TargetType::Direct, &conv.peer_id, 0, &wire)
                .await;
            self.finish_send(&uuid, sent)?;
        }
        self.emit_message_updated(&uuid);
        Ok(())
    }

    async fn run_download(self: Arc<Self>, attachment_id: &str) -> anyhow::Result<()> {
        let record = self
            .db
            .lock()
            .unwrap()
            .get_attachment(attachment_id)?
            .ok_or_else(|| anyhow::anyhow!("附件不存在"))?;
        if record.is_mine && record.transfer_state != "Active" {
            return Ok(());
        }
        let addr = self.server_addr()?;
        let cfg = self.tls_cfg();
        let mut client = HttpsClient::connect(&addr, cfg.clone()).await?;
        self.db
            .lock()
            .unwrap()
            .update_attachment_state(attachment_id, "Active", "")?;
        self.emit_transfer(
            attachment_id,
            record.transferred_bytes,
            record.file_size,
            "Active",
            "",
        );

        let safe_name = sanitize_file_name(&record.file_name);
        let files_dir = self.chat_files_dir();
        std::fs::create_dir_all(&files_dir)?;
        let dest = files_dir.join(format!("{}_{}", &record.attachment_id[..8.min(record.attachment_id.len())], safe_name));

        // Thumbnail first (small).
        if record.is_image && !record.thumb_blob_id.is_empty() && record.thumb_path.is_empty() {
            if let (Some(key), Some(nonce)) = (record.thumb_file_key, record.thumb_base_nonce) {
                let tsize = record.thumb_size;
                let th = FileCryptoHeader {
                    file_uuid: derive_file_uuid(&format!("{attachment_id}:thumb")),
                    file_key: key,
                    base_nonce: nonce,
                    chunk_size: UPLOAD_CHUNK_SIZE,
                    total_size: tsize,
                };
                let thumbs_dir = files_dir.join("thumbs");
                std::fs::create_dir_all(&thumbs_dir)?;
                let tdest = thumbs_dir.join(format!("{}.png", record.attachment_id));
                let cb = |_: u64, _: &[u8]| TransferDecision::Continue;
                if let Ok(DownloadOutcome::Completed) = attachments::download_file(
                    &mut client,
                    cfg.clone(),
                    &addr,
                    &record.thumb_blob_id,
                    &th,
                    &tdest,
                    &[],
                    &cb,
                )
                .await
                {
                    self.db.lock().unwrap().update_attachment_paths(
                        attachment_id,
                        "",
                        &tdest.to_string_lossy(),
                    )?;
                    self.emit_message_updated(&record.msg_uuid);
                }
            }
        }

        let header = FileCryptoHeader {
            file_uuid: derive_file_uuid(attachment_id),
            file_key: record.file_key,
            base_nonce: record.base_nonce,
            chunk_size: record.chunk_size,
            total_size: record.file_size,
        };
        let core = self.clone();
        let aid = attachment_id.to_string();
        let total = record.file_size;
        let progress = move |sent: u64, bm: &[u8]| -> TransferDecision {
            let db = core.db.lock().unwrap();
            let _ = db.update_attachment_progress(&aid, sent, Some(bm));
            let state = db
                .get_attachment(&aid)
                .ok()
                .flatten()
                .map(|a| a.transfer_state)
                .unwrap_or_else(|| "Active".into());
            drop(db);
            core.emit_transfer(&aid, sent, total, "Active", "");
            match state.as_str() {
                "Paused" => TransferDecision::Pause,
                "Cancelled" => TransferDecision::Cancel,
                _ => TransferDecision::Continue,
            }
        };
        // Only a user-paused transfer may reuse its partial bitmap/file.
        // Retries after failure/completion start cleanly so a stale bitmap
        // can never skip network requests and verify a zero-filled `.part`.
        let resume_bitmap: &[u8] = if record.transfer_state == "Paused" {
            &record.chunk_bitmap
        } else {
            &[]
        };
        let outcome = attachments::download_file(
            &mut client,
            cfg.clone(),
            &addr,
            &record.blob_id,
            &header,
            &dest,
            resume_bitmap,
            &progress,
        )
        .await?;
        match outcome {
            DownloadOutcome::Completed => {
                if !attachments::verify_sha256(&dest, &record.plaintext_sha256)? {
                    anyhow::bail!("文件完整性校验失败");
                }
                {
                    let db = self.db.lock().unwrap();
                    db.update_attachment_paths(attachment_id, &dest.to_string_lossy(), "")?;
                    db.update_attachment_state(attachment_id, "Completed", "")?;
                }
                self.emit_transfer(attachment_id, total, total, "Completed", "");
                self.emit_message_updated(&record.msg_uuid);
            }
            DownloadOutcome::Paused => {
                let transferred = {
                    let db = self.db.lock().unwrap();
                    db.update_attachment_state(attachment_id, "Paused", "")?;
                    db.get_attachment(attachment_id)
                        .ok()
                        .flatten()
                        .map(|a| a.transferred_bytes)
                        .unwrap_or(record.transferred_bytes)
                };
                self.emit_transfer(attachment_id, transferred, total, "Paused", "");
            }
            DownloadOutcome::Cancelled => {
                let transferred = {
                    let db = self.db.lock().unwrap();
                    db.update_attachment_state(attachment_id, "Cancelled", "")?;
                    db.get_attachment(attachment_id)
                        .ok()
                        .flatten()
                        .map(|a| a.transferred_bytes)
                        .unwrap_or(record.transferred_bytes)
                };
                self.emit_transfer(attachment_id, transferred, total, "Cancelled", "");
            }
        }
        client.close();
        Ok(())
    }

    fn emit_transfer(
        &self,
        attachment_id: &str,
        transferred: u64,
        total: u64,
        state: &str,
        error: &str,
    ) {
        let msg_uuid = self
            .db
            .lock()
            .unwrap()
            .get_attachment(attachment_id)
            .ok()
            .flatten()
            .map(|a| a.msg_uuid)
            .unwrap_or_default();
        self.emit(ipc::CoreEvent {
            kind: Some(ipc::core_event::Kind::TransferProgress(
                ipc::TransferProgressEvent {
                    attachment_id: attachment_id.to_string(),
                    msg_uuid,
                    transferred,
                    total,
                    state: state.to_string(),
                    error: error.to_string(),
                },
            )),
        });
    }

    pub async fn attachment_action(
        self: &Arc<Self>,
        attachment_id: &str,
        action: &str,
    ) -> anyhow::Result<()> {
        let record = self
            .db
            .lock()
            .unwrap()
            .get_attachment(attachment_id)?
            .ok_or_else(|| anyhow::anyhow!("附件不存在"))?;
        match action {
            "pause" => {
                self.db
                    .lock()
                    .unwrap()
                    .update_attachment_state(attachment_id, "Paused", "")?;
                self.emit_transfer(
                    attachment_id,
                    record.transferred_bytes,
                    record.file_size,
                    "Paused",
                    "",
                );
            }
            "resume" => {
                self.db
                    .lock()
                    .unwrap()
                    .update_attachment_state(attachment_id, "Active", "")?;
                if !record.blob_id.is_empty()
                    && (!record.is_mine || !Path::new(&record.local_path).is_file())
                {
                    self.spawn_download(attachment_id);
                } else if record.is_mine {
                    self.spawn_upload(attachment_id);
                } else {
                    self.spawn_download(attachment_id);
                }
            }
            "cancel" => {
                self.db
                    .lock()
                    .unwrap()
                    .update_attachment_state(attachment_id, "Cancelled", "")?;
                self.emit_transfer(attachment_id, record.transferred_bytes, record.file_size, "Cancelled", "");
            }
            "retry" => {
                self.db
                    .lock()
                    .unwrap()
                    .update_attachment_state(attachment_id, "Active", "")?;
                if record.is_mine {
                    self.spawn_upload(attachment_id);
                } else {
                    self.spawn_download(attachment_id);
                }
            }
            other => anyhow::bail!("未知的附件操作 {other}"),
        }
        Ok(())
    }

    pub fn save_attachment(&self, attachment_id: &str, target_path: &str) -> anyhow::Result<()> {
        let rec = self
            .db
            .lock()
            .unwrap()
            .get_attachment(attachment_id)?
            .ok_or_else(|| anyhow::anyhow!("附件不存在"))?;
        if rec.local_path.is_empty() {
            anyhow::bail!("文件尚未下载完成");
        }
        std::fs::copy(&rec.local_path, target_path)?;
        Ok(())
    }

    pub fn list_attachments(&self, conv_id: &str) -> anyhow::Result<Vec<ipc::Attachment>> {
        let list = self
            .db
            .lock()
            .unwrap()
            .list_attachments(if conv_id.is_empty() { None } else { Some(conv_id) })?;
        Ok(list.iter().map(attachment_proto).collect())
    }

    async fn resume_transfers(self: &Arc<Self>) -> anyhow::Result<()> {
        let list = self.db.lock().unwrap().list_unfinished_attachments()?;
        for a in list {
            // Paused and cancelled transfers are explicit user decisions; only
            // resume transfers that were interrupted while active.
            if !(a.transfer_state.is_empty()
                || a.transfer_state == "Active"
                || a.transfer_state == "Pending")
            {
                continue;
            }
            if a.is_mine {
                if a.blob_id.is_empty() {
                    self.spawn_upload(&a.attachment_id);
                }
            } else if a.blob_id.is_empty() {
                // Remote descriptor not yet available; nothing to resume.
            } else {
                self.spawn_download(&a.attachment_id);
            }
        }
        Ok(())
    }

    // ---- search / settings / backup ------------------------------------
    pub fn search(&self, query: &str) -> anyhow::Result<ipc::SearchResult> {
        let q = query.trim();
        if q.is_empty() {
            return Ok(ipc::SearchResult::default());
        }
        let lower = q.to_lowercase();
        let contacts: Vec<ipc::Contact> = self
            .db
            .lock()
            .unwrap()
            .list_contacts()?
            .into_iter()
            .filter(|c| {
                c.user_id.to_lowercase().contains(&lower)
                    || c.nickname.to_lowercase().contains(&lower)
                    || c.remark_name.to_lowercase().contains(&lower)
            })
            .map(|c| contact_proto(&c, self.is_online(&c.user_id)))
            .take(20)
            .collect();

        let groups: Vec<ipc::Conversation> = self
            .db
            .lock()
            .unwrap()
            .list_group_states()?
            .into_iter()
            .filter(|g| g.name.to_lowercase().contains(&lower))
            .filter_map(|g| {
                self.db
                    .lock()
                    .unwrap()
                    .get_conversation(&format!("group:{}", g.group_id))
                    .ok()
                    .flatten()
                    .map(|c| self.conversation_proto(&c))
            })
            .take(20)
            .collect();

        let ids = self.db.lock().unwrap().search_message_ids(q, 100)?;
        let rows = self.db.lock().unwrap().messages_by_local_ids(&ids)?;
        let messages: Vec<ipc::Message> = rows
            .iter()
            .filter_map(|m| self.message_proto(m).ok())
            .take(100)
            .collect();

        Ok(ipc::SearchResult {
            contacts,
            groups,
            messages,
            query: q.to_string(),
        })
    }

    pub fn set_settings(
        &self,
        theme: Option<&str>,
        enter_sends: Option<bool>,
        close_to_tray: Option<bool>,
        notifications: Option<bool>,
    ) -> anyhow::Result<ipc::Settings> {
        {
            let mut s = self.settings.write().unwrap();
            if let Some(t) = theme {
                s.theme = t.to_string();
                self.db.lock().unwrap().set_setting("theme", t)?;
            }
            if let Some(v) = enter_sends {
                s.enter_sends = v;
                self.db
                    .lock()
                    .unwrap()
                    .set_setting("enter_sends", if v { "1" } else { "0" })?;
            }
            if let Some(v) = close_to_tray {
                s.close_to_tray = v;
                self.db
                    .lock()
                    .unwrap()
                    .set_setting("close_to_tray", if v { "1" } else { "0" })?;
            }
            if let Some(v) = notifications {
                s.notifications = v;
                self.db
                    .lock()
                    .unwrap()
                    .set_setting("notifications", if v { "1" } else { "0" })?;
            }
        }
        Ok(self.settings_proto())
    }

    pub fn export_backup(&self, passphrase: &str, path: &str) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        if passphrase.chars().count() < 8 {
            anyhow::bail!("备份口令至少 8 位");
        }
        let blob = acc.identity.export_encrypted_backup(passphrase)?;
        let wrapper = serde_json::json!({
            "v": 1,
            "user_id": acc.user_id,
            "nickname": acc.nickname,
            "avatar": acc.avatar,
            "blob": hex::encode(blob),
        });
        std::fs::write(path, serde_json::to_vec_pretty(&wrapper)?)?;
        Ok(())
    }

    fn collect_migration_payload(&self, acc: &Account) -> anyhow::Result<MigrationPayload> {
        let vault_hex = self.vault.read().unwrap().hex();
        let (
            ratchet_sessions,
            group_states,
            my_sender_keys,
            peer_sender_keys,
            contacts,
            profiles,
            conversations,
            messages,
            attachments,
            group_prefs,
            left_groups,
        ) = {
            let db = self.db.lock().unwrap();
            (
                db.export_ratchet_sessions()?,
                db.list_group_states()?,
                db.export_my_sender_keys()?,
                db.export_peer_sender_keys()?,
                db.list_contacts()?,
                db.export_profiles()?,
                db.list_conversations()?,
                db.export_messages()?,
                db.export_attachments()?,
                db.export_group_prefs()?,
                db.export_left_groups()?,
            )
        };
        Ok(MigrationPayload {
            format: MIGRATION_FORMAT.to_string(),
            v: crate::migration_backup::MIGRATION_VERSION,
            user_id: acc.user_id.clone(),
            nickname: acc.nickname.clone(),
            avatar: acc.avatar.clone(),
            exported_at_ms: now_ms(),
            identity: acc.identity.clone(),
            spk: acc.spk.clone(),
            opks: acc.opks.clone(),
            vault_key_hex: vault_hex,
            ratchet_sessions: ratchet_sessions
                .into_iter()
                .map(|(peer_id, session)| RatchetSnapshotEntry { peer_id, session })
                .collect(),
            group_states,
            my_sender_keys,
            peer_sender_keys,
            contacts,
            profiles: profiles
                .into_iter()
                .map(|(user_id, nickname, avatar)| ProfileSnapshotEntry {
                    user_id,
                    nickname,
                    avatar,
                })
                .collect(),
            conversations,
            messages,
            attachments,
            group_prefs: group_prefs
                .into_iter()
                .map(|(group_id, prefs)| GroupPrefsSnapshotEntry { group_id, prefs })
                .collect(),
            left_groups,
        })
    }

    /// Creates a v2 full-migration backup containing identity/prekey material,
    /// ratchet/group key state, the local vault key and an encrypted logical
    /// snapshot of local chat data. Forward-secrecy note: ratchet keys and
    /// prekeys are deliberately retained inside this encrypted package so
    /// historical ciphertext remains decryptable after migration; the package
    /// is protected by the user's independent backup password and never
    /// uploaded in plaintext.
    pub fn export_migration_backup(&self, passphrase: &str, path: &str) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        if passphrase.chars().count() < 8 {
            anyhow::bail!("备份密码至少 8 位");
        }
        let payload = self.collect_migration_payload(&acc)?;
        let pkg = build_migration_package(passphrase, &payload)?;
        std::fs::write(path, &pkg.bytes)?;
        Ok(())
    }

    pub async fn import_backup(
        self: &Arc<Self>,
        path: &str,
        passphrase: &str,
    ) -> anyhow::Result<ipc::Account> {
        let raw = std::fs::read(path)?;
        let v: serde_json::Value = serde_json::from_slice(&raw)
            .map_err(|_| anyhow::anyhow!("备份文件已损坏：无法解析备份格式"))?;
        let version = v.get("v").and_then(|x| x.as_u64()).unwrap_or(0);
        let is_migration = v.get("format").and_then(|x| x.as_str()) == Some(MIGRATION_FORMAT)
            || v.get("kind").and_then(|x| x.as_str()) == Some(MIGRATION_KIND)
            || version >= 2;
        if is_migration {
            return self.restore_migration_package_bytes(&raw, passphrase).await;
        }
        if version != 1 {
            anyhow::bail!("备份版本不兼容或格式无法识别");
        }
        let uid = v["user_id"].as_str().unwrap_or_default().to_string();
        let nickname = v["nickname"].as_str().unwrap_or_default().to_string();
        let avatar = v["avatar"].as_str().unwrap_or_default().to_string();
        let blob = hex::decode(v["blob"].as_str().unwrap_or_default())?;
        let identity = IdentityKeyPair::import_encrypted_backup(&blob, passphrase)
            .map_err(|_| anyhow::anyhow!("备份密码错误或身份备份已损坏"))?;
        if uid.is_empty() {
            anyhow::bail!("备份文件已损坏：账号信息为空");
        }

        let current = self.account.read().unwrap().clone();
        if let Some(acc) = &current {
            if acc.user_id == uid && acc.identity.sign_public != identity.sign_public {
                anyhow::bail!(
                    "本地已存在账号 {}，但本地身份密钥与备份不一致；为保护现有密钥已取消恢复。请先导出当前备份或移除该本地账号。",
                    uid
                );
            }
        }
        let current_uid = self.account_summary().map(|(u, _)| u);
        if current_uid.as_deref() != Some(uid.as_str()) {
            self.switch_account_storage(&uid, true)?;
        }
        let spk = SignedPreKey::generate(1, &identity);
        let opks: Vec<OneTimePreKey> = (1..=20).map(OneTimePreKey::generate).collect();
        {
            let db = self.db.lock().unwrap();
            db.save_identity(&uid, &nickname, &identity, &spk, &opks)?;
            db.update_account_profile(&nickname, &avatar)?;
        }
        {
            let mut acc = self.account.write().unwrap();
            *acc = Some(Account {
                user_id: uid.clone(),
                nickname: nickname.clone(),
                avatar: avatar.clone(),
                identity,
                spk,
                opks,
            });
        }
        if !self.settings_data().server_addr.is_empty() {
            let acc = self.require_account()?;
            let cfg = self.tls_cfg();
            let _ = net_client::register_http(
                &self.settings_data().server_addr,
                cfg,
                &uid,
                &nickname,
                &avatar,
                &acc.identity,
                &acc.spk,
                &acc.opks,
            )
            .await;
        }
        let acc = self.require_account()?;
        Ok(account_proto(&acc, &self.settings_data()))
    }

    async fn restore_migration_package_bytes(
        self: &Arc<Self>,
        raw: &[u8],
        passphrase: &str,
    ) -> anyhow::Result<ipc::Account> {
        let (_env, payload) = open_migration_package(raw, passphrase)?;
        let uid = payload.user_id.trim().to_string();
        if uid.is_empty() || uid.len() > 64 {
            anyhow::bail!("备份文件已损坏：账号信息无效");
        }
        let safe = sanitize_account_dir(&uid);
        let target_dir = self.data_dir.join(&safe);
        let target_chat_data = target_dir.join("chat_data");
        let target_db_path = target_chat_data.join("messages.db");
        let target_vault_path = target_chat_data.join("vault.key");

        let current_acc = self.account.read().unwrap().clone();
        if let Some(acc) = &current_acc {
            if acc.user_id == uid && acc.identity.sign_public != payload.identity.sign_public {
                anyhow::bail!(
                    "本地已存在账号 {}，但本地身份密钥与备份不一致；为保护现有密钥已取消恢复。原数据未改动，请先导出当前备份或移除该本地账号后重试。",
                    uid
                );
            }
        }

        let ts = now_ms();
        let had_existing = target_db_path.is_file() || target_vault_path.is_file();
        let snapshot_dir = self
            .data_dir
            .join("_restore_backups")
            .join(format!("{}-{}", safe, ts));
        let mut rollback_path: Option<PathBuf> = None;
        if had_existing {
            // Chat data is the only thing replaced by restore; snapshot it for rollback.
            if target_chat_data.is_dir() {
                copy_dir_recursive(&target_chat_data, &snapshot_dir.join("chat_data"))?;
                rollback_path = Some(snapshot_dir.clone());
            }
        }

        let active_matches_target = self.current_account_dir() == target_dir
            && current_acc.as_ref().map(|a| a.user_id == uid).unwrap_or(false);
        let mut hold_dir: Option<PathBuf> = None;
        if active_matches_target {
            // Close the currently open target database before replacing its files.
            let hold_root = self.data_dir.join(format!("_restore_hold-{}", ts));
            let hold_chat = hold_root.join("chat_data");
            std::fs::create_dir_all(&hold_chat)?;
            let hold_vault = vault::load_or_create_vault_key(&hold_chat)?;
            let hold_db = LocalDb::open(&hold_chat.join("messages.db"), hold_vault.clone())?;
            *self.db.lock().unwrap() = hold_db;
            *self.vault.write().unwrap() = hold_vault;
            *self.account_dir.write().unwrap() = hold_root.clone();
            hold_dir = Some(hold_root);
        }

        if target_chat_data.exists() {
            std::fs::remove_dir_all(&target_chat_data)
                .with_context(|| format!("清理目标目录失败：{}", target_chat_data.display()))?;
        }
        std::fs::create_dir_all(&target_chat_data)?;
        std::fs::create_dir_all(target_dir.join("chat_files/thumbs"))?;

        let vault_bytes: [u8; 32] = hex::decode(&payload.vault_key_hex)
            .map_err(|_| anyhow::anyhow!("备份文件已损坏：本地数据库密钥无效"))?
            .try_into()
            .map_err(|_| anyhow::anyhow!("备份文件已损坏：本地数据库密钥长度无效"))?;
        let restored_vault = VaultKey::from_bytes(vault_bytes);
        vault::save_vault_key_file(&target_vault_path, &restored_vault)?;
        let new_db = LocalDb::open(&target_db_path, restored_vault.clone())?;
        new_db.save_identity(
            &uid,
            &payload.nickname,
            &payload.identity,
            &payload.spk,
            &payload.opks,
        )?;
        new_db.update_account_profile(&payload.nickname, &payload.avatar)?;
        for r in &payload.ratchet_sessions {
            new_db.save_ratchet_session(&r.peer_id, &r.session)?;
        }
        for g in &payload.group_states {
            new_db.save_group_state(g)?;
        }
        for sk in &payload.my_sender_keys {
            new_db.save_my_sender_key(sk)?;
        }
        for rec in &payload.peer_sender_keys {
            new_db.save_peer_sender_key(rec)?;
        }
        let profiles: Vec<(String, String, String)> = payload
            .profiles
            .iter()
            .map(|p| (p.user_id.clone(), p.nickname.clone(), p.avatar.clone()))
            .collect();
        let group_prefs: Vec<(String, GroupPrefs)> = payload
            .group_prefs
            .iter()
            .map(|g| (g.group_id.clone(), g.prefs.clone()))
            .collect();
        new_db.import_chat_snapshot(
            &payload.contacts,
            &profiles,
            &payload.conversations,
            &payload.messages,
            &payload.attachments,
            &group_prefs,
            &payload.left_groups,
        )?;

        let prev_settings = self.settings_data();
        let _ = new_db.set_setting("theme", &prev_settings.theme);
        let _ = new_db.set_setting("enter_sends", if prev_settings.enter_sends { "1" } else { "0" });
        let _ = new_db.set_setting("close_to_tray", if prev_settings.close_to_tray { "1" } else { "0" });
        let _ = new_db.set_setting("notifications", if prev_settings.notifications { "1" } else { "0" });
        if !prev_settings.server_addr.is_empty() {
            let _ = new_db.set_setting("server_addr", &prev_settings.server_addr);
            let _ = new_db.set_setting("relay_addr", &prev_settings.server_addr);
        }
        if !prev_settings.server_fingerprint.is_empty() {
            let _ = new_db.set_setting("server_fingerprint", &prev_settings.server_fingerprint);
        }
        let loaded_settings = load_settings_from_db(&new_db)?;

        if let Some(net) = self.net.lock().await.take() {
            net.shutdown().await;
        }
        self.logged_in.store(false, Ordering::SeqCst);
        *self.connection.write().unwrap() = "offline".into();

        let restored_account = Account {
            user_id: uid.clone(),
            nickname: payload.nickname.clone(),
            avatar: payload.avatar.clone(),
            identity: payload.identity.clone(),
            spk: payload.spk.clone(),
            opks: payload.opks.clone(),
        };
        *self.db.lock().unwrap() = new_db;
        *self.vault.write().unwrap() = restored_vault;
        *self.account_dir.write().unwrap() = target_dir.clone();
        *self.account.write().unwrap() = Some(restored_account.clone());
        *self.settings.write().unwrap() = loaded_settings;
        self.presence.write().unwrap().clear();
        std::fs::write(self.data_dir.join("active_account"), &safe)?;
        if let Some(h) = hold_dir {
            let _ = std::fs::remove_dir_all(h);
        }

        if let Some(p) = rollback_path {
            self.toast(
                format!(
                    "完整迁移备份已恢复；恢复前的本地数据已备份到 {}（崩溃或异常时可回滚该目录）",
                    p.display()
                ),
                0,
            );
        }
        Ok(account_proto(&restored_account, &self.settings_data()))
    }

    pub async fn upload_migration_backup(
        self: &Arc<Self>,
        passphrase: &str,
        overwrite: bool,
    ) -> anyhow::Result<()> {
        let acc = self.require_account()?;
        if passphrase.chars().count() < 8 {
            anyhow::bail!("备份密码至少 8 位");
        }
        let addr = self.server_addr()?;
        let cfg = self.tls_cfg();
        let payload = self.collect_migration_payload(&acc)?;
        let pkg = build_migration_package(passphrase, &payload)?;
        let res = net_client::upload_migration_backup(
            &addr,
            cfg,
            &acc.user_id,
            &acc.identity,
            &pkg.bytes,
            &pkg.recovery_pub_hex,
            &pkg.salt_hex,
            pkg.kdf_iterations,
            &pkg.kdf_algorithm,
            overwrite,
        )
        .await?;
        if res.duplicate {
            self.toast(
                format!("服务器上已存在相同的完整迁移备份（版本 {}），未重复上传", res.version),
                0,
            );
        } else {
            self.toast(
                format!(
                    "完整迁移备份已上传到服务器（版本 {}，{} 字节）",
                    res.version, res.size
                ),
                0,
            );
        }
        Ok(())
    }

    pub async fn restore_migration_backup_from_server(
        self: &Arc<Self>,
        user_id: &str,
        passphrase: &str,
        server_addr: &str,
        server_fingerprint: &str,
    ) -> anyhow::Result<ipc::Account> {
        let uid = user_id.trim();
        if uid.is_empty() || uid.len() > 64 {
            anyhow::bail!("请输入要恢复的账号 ID");
        }
        if passphrase.chars().count() < 8 {
            anyhow::bail!("备份密码至少 8 位");
        }
        let normalized = normalize_addr(server_addr);
        if normalized.is_empty() {
            anyhow::bail!("尚未选择中继服务器，请先在登录页发现或输入服务器地址");
        }
        if let Some(problem) = server_addr_problem(&normalized) {
            anyhow::bail!("服务器地址不可用：{problem}");
        }
        let fp = if server_fingerprint.trim().is_empty() {
            net_client::probe_server_fingerprint(&normalized).await?
        } else {
            server_fingerprint.trim().to_lowercase()
        };
        let cfg = build_pinned_tls_config(fp.clone());
        let meta = net_client::fetch_backup_meta(&normalized, cfg.clone(), uid).await?;
        if !meta.exists {
            anyhow::bail!("服务器上不存在账号 {} 的完整迁移备份", uid);
        }
        if meta.kdf.algorithm != BACKUP_KDF_ALGORITHM {
            anyhow::bail!("服务器备份使用了不支持的 KDF 算法：{}", meta.kdf.algorithm);
        }
        let salt = hex::decode(&meta.kdf.salt_hex)
            .map_err(|_| anyhow::anyhow!("服务器备份元数据已损坏：盐值无效"))?;
        if salt.len() != crypto_e2ee::backup::SALT_LEN {
            anyhow::bail!("服务器备份元数据已损坏：盐值长度无效");
        }
        let derived_pub =
            crypto_e2ee::backup::recovery_public_from_password(passphrase, &salt, meta.kdf.iterations)
                .map_err(|_| anyhow::anyhow!("备份参数无效"))?;
        if hex::encode(derived_pub) != meta.recovery_pub_hex.to_lowercase() {
            anyhow::bail!("备份密码错误");
        }
        let recovery_key =
            crypto_e2ee::backup::recovery_key_from_password(passphrase, &salt, meta.kdf.iterations)
                .map_err(|_| anyhow::anyhow!("备份参数无效"))?;
        let downloaded = net_client::download_migration_backup_recovery(
            &normalized,
            cfg,
            uid,
            &recovery_key,
            None,
        )
        .await?;
        self.restore_migration_package_bytes(&downloaded.bytes, passphrase)
            .await?;
        // Persist the server used for recovery so the subsequent login reconnects automatically.
        self.set_server(&normalized, &fp)?;
        let acc = self.require_account()?;
        Ok(account_proto(&acc, &self.settings_data()))
    }

    pub fn list_contacts_proto(&self) -> anyhow::Result<Vec<ipc::Contact>> {
        self.list_contacts()
    }
}

// ---- DTO helpers --------------------------------------------------------

fn display_addr(addr: &str) -> String {
    addr.to_string()
}

fn normalize_addr(addr: &str) -> String {
    addr.trim()
        .trim_start_matches("wss://")
        .trim_start_matches("https://")
        .trim_start_matches("http://")
        .trim_end_matches('/')
        .to_string()
}

fn split_server_addr(addr: &str) -> Option<(&str, u16)> {
    if addr.contains('[') || addr.contains(']') || addr.matches(':').count() != 1 {
        return None;
    }
    let (host, port) = addr.rsplit_once(':')?;
    let host = host.trim();
    if host.is_empty() {
        return None;
    }
    Some((host, port.trim().parse().ok()?))
}

fn server_addr_problem(addr: &str) -> Option<String> {
    if addr.contains('[') || addr.contains(']') || addr.matches(':').count() > 1 {
        return Some("仅支持 IPv4 地址，不支持 IPv6（格式例如 192.168.1.10:8443）".into());
    }
    let Some((host, port)) = split_server_addr(addr) else {
        return Some("地址格式应为 IPv4:端口（例如 192.168.1.10:8443）".into());
    };
    if port == 0 {
        return Some("端口号无效".into());
    }
    if host.parse::<std::net::Ipv6Addr>().is_ok() {
        return Some("仅支持 IPv4 地址，不支持 IPv6".into());
    }
    if let Ok(v4) = host.parse::<std::net::Ipv4Addr>() {
        if v4.is_unspecified()
            || v4.is_multicast()
            || v4.is_broadcast()
            || (v4.octets()[0] == 169 && v4.octets()[1] == 254)
        {
            return Some("请使用有效的局域网 IPv4 地址（不支持 0.0.0.0、组播或 169.254.x.x）".into());
        }
    }
    None
}

fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

fn account_proto(acc: &Account, settings: &SettingsData) -> ipc::Account {
    ipc::Account {
        user_id: acc.user_id.clone(),
        nickname: acc.nickname.clone(),
        server_addr: display_addr(&settings.server_addr),
        server_name: String::new(),
        avatar: acc.avatar.clone(),
    }
}

fn contact_proto(c: &ContactRecord, online: bool) -> ipc::Contact {
    ipc::Contact {
        user_id: c.user_id.clone(),
        nickname: c.nickname.clone(),
        remark: c.remark_name.clone(),
        ik_sign_pub_hex: hex::encode(&c.ik_sign_pub),
        ik_dh_pub_hex: hex::encode(&c.ik_dh_pub),
        verified: c.safety_verified,
        key_changed: c.key_changed_unacked,
        blocked: c.blocked,
        online,
        avatar: c.avatar.clone(),
    }
}

fn attachment_proto(a: &AttachmentRecord) -> ipc::Attachment {
    ipc::Attachment {
        attachment_id: a.attachment_id.clone(),
        msg_uuid: a.msg_uuid.clone(),
        blob_id: a.blob_id.clone(),
        file_name: a.file_name.clone(),
        file_size: a.file_size,
        mime_type: a.mime_type.clone(),
        local_path: a.local_path.clone(),
        thumb_path: a.thumb_path.clone(),
        transfer_state: a.transfer_state.clone(),
        transferred_bytes: a.transferred_bytes,
        total_bytes: a.file_size,
        width: a.width,
        height: a.height,
        is_image: a.is_image,
        error: a.error.clone(),
        is_mine: a.is_mine,
    }
}

fn build_group_state(
    acc: &Account,
    group_id: &str,
    name: &str,
    announcement: &str,
    epoch: u64,
    members: Vec<GroupMemberEntry>,
    prev: Option<&GroupState>,
) -> GroupState {
    let prev_hash = prev.map(|p| p.state_hash()).unwrap_or([0u8; 32]);
    let mut state = GroupState {
        group_id: group_id.to_string(),
        epoch,
        name: name.to_string(),
        announcement: announcement.to_string(),
        members,
        prev_state_hash: prev_hash,
        signer_id: acc.user_id.clone(),
        signature: Vec::new(),
    };
    state.sign_in_place(&acc.identity.sign_secret);
    state
}

/// Deterministic 16-byte file id from an attachment id. The AAD binds this
/// value, so upload and download must derive it identically on both clients.
fn derive_file_uuid(seed: &str) -> [u8; 16] {
    let digest = Sha256::digest(seed.as_bytes());
    let mut out = [0u8; 16];
    out.copy_from_slice(&digest[..16]);
    out
}

fn sanitize_file_name(name: &str) -> String {
    let cleaned: String = name
        .chars()
        .map(|c| match c {
            '/' | '\\' | ':' | '*' | '?' | '"' | '<' | '>' | '|' => '_',
            c if (c as u32) < 0x20 => '_',
            c => c,
        })
        .collect();
    let trimmed = cleaned.trim().trim_matches('.');
    if trimmed.is_empty() {
        "file".to_string()
    } else if trimmed.chars().count() > 120 {
        trimmed.chars().take(120).collect()
    } else {
        trimmed.to_string()
    }
}

fn debug_key_dist_failure(peer: &str, err: &anyhow::Error) {
    tracing::debug!(peer = %peer, error = %err, "sender key distribution failed");
}

fn hash_login_password(password: &str, salt: &[u8]) -> String {
    // Iterated SHA-256 is deliberately simple and dependency-free. It protects
    // the local login gate; message keys remain protected by the E2EE vault.
    let mut digest = Sha256::new();
    digest.update(b"LanWeChat-local-login-v1");
    digest.update(salt);
    digest.update(password.as_bytes());
    let mut out = digest.finalize().to_vec();
    for _ in 0..80_000 {
        let mut round = Sha256::new();
        round.update(&out);
        round.update(salt);
        out = round.finalize().to_vec();
    }
    hex::encode(out)
}

fn store_login_password(db: &LocalDb, password: &str) -> anyhow::Result<()> {
    let mut salt = [0u8; 16];
    OsRng.fill_bytes(&mut salt);
    let salt_hex = hex::encode(salt);
    let hash = hash_login_password(password, &salt);
    db.set_setting("login_password_salt", &salt_hex)?;
    db.set_setting("login_password_hash", &hash)?;
    Ok(())
}

fn verify_login_password(salt_hex: &str, expected_hash: &str, password: &str) -> bool {
    let Ok(salt) = hex::decode(salt_hex) else {
        return false;
    };
    let candidate = hash_login_password(password, &salt);
    if candidate.len() != expected_hash.len() {
        return false;
    }
    candidate
        .bytes()
        .zip(expected_hash.bytes())
        .fold(0u8, |acc, (a, b)| acc | (a ^ b))
        == 0
}
