use std::collections::HashSet;
use std::path::Path;
use std::sync::Mutex;
use std::time::{SystemTime, UNIX_EPOCH};

use chacha20poly1305::aead::{Aead, KeyInit, Payload};
use chacha20poly1305::{ChaCha20Poly1305, Nonce};
use crypto_e2ee::double_ratchet::DoubleRatchetSession;
use crypto_e2ee::identity::{IdentityKeyPair, OneTimePreKey, SignedPreKey};
use crypto_e2ee::sender_keys::{GroupState, SenderKeyRecord, SenderKeyState};
use hkdf::Hkdf;
use hmac::{Hmac, Mac};
use rand::rngs::OsRng;
use rand::RngCore;
use rusqlite::{params, Connection, OptionalExtension, Transaction};
use serde::{Deserialize, Serialize};
use sha2::Sha256;

pub use crate::vault::VaultKey;

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct StoredMessage {
    pub local_id: i64,
    pub msg_uuid: String,
    pub conv_id: String,
    pub sender_id: String,
    pub sender_name: String,
    pub msg_type: String,
    /// Decrypted JSON content (never stored in plaintext).
    pub content_json: String,
    pub reply_to_msg_uuid: Option<String>,
    pub send_status: String,
    pub created_at_ms: i64,
    pub is_revoked: bool,
    pub attachment_id: Option<String>,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct ConversationRecord {
    pub conv_id: String,
    pub conv_type: String,
    pub peer_id: String,
    pub title: String,
    pub last_msg_preview: String,
    pub last_msg_at_ms: i64,
    pub unread_count: u32,
    pub at_me_count: u32,
    pub draft_text: String,
    pub is_pinned: bool,
    pub is_muted: bool,
    pub member_ids: Vec<String>,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct ContactRecord {
    pub user_id: String,
    pub remark_name: String,
    pub nickname: String,
    pub ik_sign_pub: Vec<u8>,
    pub ik_dh_pub: Vec<u8>,
    pub safety_verified: bool,
    pub key_changed_unacked: bool,
    pub blocked: bool,
    pub avatar: String,
    /// Group name chosen by the contact themselves (synced via their profile).
    pub profile_group: String,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct AttachmentRecord {
    pub attachment_id: String,
    pub msg_uuid: String,
    pub conv_id: String,
    pub blob_id: String,
    pub upload_id: String,
    pub file_name: String,
    pub file_size: u64,
    pub mime_type: String,
    pub file_key: [u8; 32],
    pub base_nonce: [u8; 12],
    pub chunk_size: u32,
    pub total_chunks: u32,
    pub plaintext_sha256: String,
    pub local_path: String,
    pub thumb_path: String,
    pub thumb_blob_id: String,
    pub thumb_file_key: Option<[u8; 32]>,
    pub thumb_base_nonce: Option<[u8; 12]>,
    pub thumb_size: u64,
    pub width: u32,
    pub height: u32,
    pub is_image: bool,
    pub transfer_state: String,
    pub transferred_bytes: u64,
    pub chunk_bitmap: Vec<u8>,
    pub is_mine: bool,
    pub error: String,
    pub created_at_ms: i64,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct GroupPrefs {
    pub my_alias: String,
    pub muted: bool,
    pub pinned: bool,
}

pub struct LocalDb {
    conn: Mutex<Connection>,
    vault: VaultKey,
    search_key: [u8; 32],
}

fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

fn derive_search_key(vault: &VaultKey) -> [u8; 32] {
    let hk = Hkdf::<Sha256>::new(Some(b"LANWECHAT_FTS_SALT_V1"), vault.as_bytes());
    let mut out = [0u8; 32];
    let _ = hk.expand(b"LANWECHAT_FTS_INDEX_V1", &mut out);
    out
}

/// Hashes character trigrams so that the FTS index never contains plaintext.
fn hash_trigrams(search_key: &[u8; 32], text: &str) -> String {
    let chars: Vec<char> = text.chars().flat_map(|c| c.to_lowercase()).collect();
    if chars.len() < 3 {
        return String::new();
    }
    let mut seen = HashSet::new();
    let mut tokens = Vec::new();
    for i in 0..=chars.len() - 3 {
        let tri: String = chars[i..i + 3].iter().collect();
        if !seen.insert(tri.clone()) {
            continue;
        }
        let mut mac = <Hmac<Sha256> as Mac>::new_from_slice(search_key).expect("hmac key");
        mac.update(tri.as_bytes());
        tokens.push(hex::encode(mac.finalize().into_bytes()));
    }
    tokens.join(" ")
}

fn query_phrase(search_key: &[u8; 32], query: &str) -> Option<String> {
    let chars: Vec<char> = query.chars().flat_map(|c| c.to_lowercase()).collect();
    if chars.len() < 3 {
        return None;
    }
    let mut tokens = Vec::new();
    for i in 0..=chars.len() - 3 {
        let tri: String = chars[i..i + 3].iter().collect();
        let mut mac = <Hmac<Sha256> as Mac>::new_from_slice(search_key).expect("hmac key");
        mac.update(tri.as_bytes());
        tokens.push(hex::encode(mac.finalize().into_bytes()));
    }
    Some(format!("\"{}\"", tokens.join(" ")))
}

impl LocalDb {
    pub fn open(db_path: &Path, vault: VaultKey) -> anyhow::Result<Self> {
        if let Some(parent) = db_path.parent() {
            std::fs::create_dir_all(parent)?;
        }
        let conn = Connection::open(db_path)?;

        #[cfg(feature = "sqlcipher")]
        {
            // Full-page SQLCipher encryption (defense in depth on top of per-field AEAD).
            conn.execute_batch(&format!("PRAGMA key = \"x'{}'\";", vault.hex()))?;
            conn.execute_batch("PRAGMA cipher_compatibility = 4;")?;
        }

        conn.execute_batch(
            "
            PRAGMA journal_mode = WAL;
            PRAGMA foreign_keys = ON;
            PRAGMA secure_delete = ON;

            CREATE TABLE IF NOT EXISTS account_meta (
                key TEXT PRIMARY KEY,
                enc_value BLOB NOT NULL
            );

            CREATE TABLE IF NOT EXISTS contacts (
                user_id TEXT PRIMARY KEY,
                remark_name TEXT NOT NULL DEFAULT '',
                nickname TEXT NOT NULL DEFAULT '',
                ik_sign_pub BLOB NOT NULL,
                ik_dh_pub BLOB NOT NULL,
                safety_verified INTEGER NOT NULL DEFAULT 0,
                key_changed_unacked INTEGER NOT NULL DEFAULT 0,
                blocked INTEGER NOT NULL DEFAULT 0,
                avatar TEXT NOT NULL DEFAULT '',
                profile_group TEXT NOT NULL DEFAULT ''
            );

            CREATE TABLE IF NOT EXISTS profiles (
                user_id TEXT PRIMARY KEY,
                nickname TEXT NOT NULL DEFAULT '',
                avatar TEXT NOT NULL DEFAULT ''
            );

            CREATE TABLE IF NOT EXISTS conversations (
                conv_id TEXT PRIMARY KEY,
                conv_type TEXT NOT NULL,
                peer_id TEXT NOT NULL,
                title TEXT NOT NULL DEFAULT '',
                last_msg_preview TEXT NOT NULL DEFAULT '',
                last_msg_at_ms INTEGER NOT NULL DEFAULT 0,
                unread_count INTEGER NOT NULL DEFAULT 0,
                at_me_count INTEGER NOT NULL DEFAULT 0,
                draft_text TEXT NOT NULL DEFAULT '',
                is_pinned INTEGER NOT NULL DEFAULT 0,
                is_muted INTEGER NOT NULL DEFAULT 0,
                member_ids_json TEXT NOT NULL DEFAULT '[]',
                updated_at_ms INTEGER NOT NULL DEFAULT 0
            );

            CREATE TABLE IF NOT EXISTS messages (
                local_id INTEGER PRIMARY KEY AUTOINCREMENT,
                msg_uuid TEXT UNIQUE NOT NULL,
                conv_id TEXT NOT NULL,
                sender_id TEXT NOT NULL,
                sender_name TEXT NOT NULL DEFAULT '',
                msg_type TEXT NOT NULL,
                enc_content BLOB NOT NULL,
                reply_to_msg_uuid TEXT,
                send_status TEXT NOT NULL,
                created_at_ms INTEGER NOT NULL,
                is_revoked INTEGER NOT NULL DEFAULT 0,
                attachment_id TEXT
            );

            CREATE INDEX IF NOT EXISTS idx_messages_conv_time
                ON messages(conv_id, created_at_ms, local_id);

            CREATE TABLE IF NOT EXISTS attachments (
                attachment_id TEXT PRIMARY KEY,
                msg_uuid TEXT NOT NULL,
                conv_id TEXT NOT NULL,
                blob_id TEXT NOT NULL DEFAULT '',
                upload_id TEXT NOT NULL DEFAULT '',
                file_size INTEGER NOT NULL DEFAULT 0,
                chunk_size INTEGER NOT NULL DEFAULT 0,
                total_chunks INTEGER NOT NULL DEFAULT 0,
                plaintext_sha256 TEXT NOT NULL DEFAULT '',
                enc_keys BLOB NOT NULL,
                enc_meta BLOB NOT NULL,
                transfer_state TEXT NOT NULL DEFAULT 'Pending',
                transferred_bytes INTEGER NOT NULL DEFAULT 0,
                chunk_bitmap BLOB NOT NULL DEFAULT X'',
                is_mine INTEGER NOT NULL DEFAULT 0,
                created_at_ms INTEGER NOT NULL DEFAULT 0
            );

            CREATE TABLE IF NOT EXISTS ratchet_sessions (
                peer_id TEXT PRIMARY KEY,
                enc_session BLOB NOT NULL,
                updated_at_ms INTEGER NOT NULL
            );

            CREATE TABLE IF NOT EXISTS group_states (
                group_id TEXT PRIMARY KEY,
                epoch INTEGER NOT NULL,
                enc_state BLOB NOT NULL
            );

            CREATE TABLE IF NOT EXISTS group_prefs (
                group_id TEXT PRIMARY KEY,
                my_alias TEXT NOT NULL DEFAULT '',
                muted INTEGER NOT NULL DEFAULT 0,
                pinned INTEGER NOT NULL DEFAULT 0
            );

            CREATE TABLE IF NOT EXISTS my_sender_keys (
                group_id TEXT PRIMARY KEY,
                epoch INTEGER NOT NULL,
                enc_state BLOB NOT NULL
            );

            CREATE TABLE IF NOT EXISTS peer_sender_keys (
                group_id TEXT NOT NULL,
                sender_id TEXT NOT NULL,
                epoch INTEGER NOT NULL,
                enc_record BLOB NOT NULL,
                PRIMARY KEY (group_id, sender_id)
            );

            CREATE TABLE IF NOT EXISTS outbox (
                msg_uuid TEXT PRIMARY KEY,
                conv_id TEXT NOT NULL,
                target_type INTEGER NOT NULL,
                target_id TEXT NOT NULL,
                epoch INTEGER NOT NULL,
                wire BLOB NOT NULL,
                created_at_ms INTEGER NOT NULL
            );

            -- Group ciphertext that arrived before its sender-key distribution.
            -- Keeping it here (instead of dropping + asking the sender to resend)
            -- guarantees the first group message is never lost to a key race.
            CREATE TABLE IF NOT EXISTS pending_group_inbox (
                msg_uuid TEXT PRIMARY KEY,
                group_id TEXT NOT NULL,
                sender_id TEXT NOT NULL,
                payload BLOB NOT NULL,
                created_at_ms INTEGER NOT NULL
            );
            CREATE INDEX IF NOT EXISTS idx_pending_group_sender
                ON pending_group_inbox(group_id, sender_id);

            CREATE TABLE IF NOT EXISTS settings (
                key TEXT PRIMARY KEY,
                value TEXT NOT NULL
            );

            CREATE VIRTUAL TABLE IF NOT EXISTS messages_fts USING fts5(tokens, tokenize='unicode61');
            ",
        )?;
        let _ = conn.execute(
            "ALTER TABLE contacts ADD COLUMN avatar TEXT NOT NULL DEFAULT ''",
            [],
        );
        let _ = conn.execute(
            "ALTER TABLE contacts ADD COLUMN profile_group TEXT NOT NULL DEFAULT ''",
            [],
        );
        let _ = conn.execute(
            "ALTER TABLE profiles ADD COLUMN avatar TEXT NOT NULL DEFAULT ''",
            [],
        );
        Ok(Self {
            conn: Mutex::new(conn),
            search_key: derive_search_key(&vault),
            vault,
        })
    }

    // ---- crypto helpers -------------------------------------------------
    fn encrypt(&self, aad: &[u8], plaintext: &[u8]) -> anyhow::Result<Vec<u8>> {
        let mut nonce = [0u8; 12];
        OsRng.fill_bytes(&mut nonce);
        let cipher = ChaCha20Poly1305::new_from_slice(self.vault.as_bytes())
            .map_err(|_| anyhow::anyhow!("invalid vault key"))?;
        let ct = cipher
            .encrypt(
                Nonce::from_slice(&nonce),
                Payload {
                    msg: plaintext,
                    aad,
                },
            )
            .map_err(|_| anyhow::anyhow!("vault encrypt failed"))?;
        let mut out = Vec::with_capacity(12 + ct.len());
        out.extend_from_slice(&nonce);
        out.extend_from_slice(&ct);
        Ok(out)
    }

    fn decrypt(&self, aad: &[u8], blob: &[u8]) -> anyhow::Result<Vec<u8>> {
        if blob.len() < 28 {
            anyhow::bail!("corrupt vault blob");
        }
        let cipher = ChaCha20Poly1305::new_from_slice(self.vault.as_bytes())
            .map_err(|_| anyhow::anyhow!("invalid vault key"))?;
        cipher
            .decrypt(
                Nonce::from_slice(&blob[..12]),
                Payload {
                    msg: &blob[12..],
                    aad,
                },
            )
            .map_err(|_| anyhow::anyhow!("vault decrypt failed"))
    }

    // ---- account meta ---------------------------------------------------
    pub fn save_identity(
        &self,
        user_id: &str,
        nickname: &str,
        id: &IdentityKeyPair,
        spk: &SignedPreKey,
        opks: &[OneTimePreKey],
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let tx = conn.unchecked_transaction()?;
        let put = |tx: &Transaction, key: &str, plain: &[u8]| -> anyhow::Result<()> {
            let enc = self.encrypt(format!("meta:{key}").as_bytes(), plain)?;
            tx.execute(
                "INSERT OR REPLACE INTO account_meta (key, enc_value) VALUES (?1, ?2)",
                params![key, enc],
            )?;
            Ok(())
        };
        put(&tx, "user_id", user_id.as_bytes())?;
        put(&tx, "nickname", nickname.as_bytes())?;
        put(&tx, "identity", &serde_json::to_vec(id)?)?;
        put(&tx, "spk", &serde_json::to_vec(spk)?)?;
        put(&tx, "opks", &serde_json::to_vec(opks)?)?;
        tx.commit()?;
        Ok(())
    }

    pub fn load_identity(
        &self,
    ) -> anyhow::Result<Option<(String, String, IdentityKeyPair, SignedPreKey, Vec<OneTimePreKey>)>> {
        let conn = self.conn.lock().unwrap();
        let get_blob = |k: &str| -> anyhow::Result<Option<Vec<u8>>> {
            Ok(conn
                .query_row(
                    "SELECT enc_value FROM account_meta WHERE key = ?1",
                    params![k],
                    |r| r.get(0),
                )
                .optional()?)
        };
        let (Some(u_b), Some(n_b), Some(id_b), Some(spk_b), Some(opk_b)) = (
            get_blob("user_id")?,
            get_blob("nickname")?,
            get_blob("identity")?,
            get_blob("spk")?,
            get_blob("opks")?,
        ) else {
            return Ok(None);
        };
        let uid = String::from_utf8(self.decrypt(b"meta:user_id", &u_b)?)?;
        let nickname = String::from_utf8(self.decrypt(b"meta:nickname", &n_b)?)?;
        let id: IdentityKeyPair = serde_json::from_slice(&self.decrypt(b"meta:identity", &id_b)?)?;
        let spk: SignedPreKey = serde_json::from_slice(&self.decrypt(b"meta:spk", &spk_b)?)?;
        let opks: Vec<OneTimePreKey> =
            serde_json::from_slice(&self.decrypt(b"meta:opks", &opk_b)?)?;
        Ok(Some((uid, nickname, id, spk, opks)))
    }

    pub fn save_opks(&self, opks: &[OneTimePreKey]) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let enc = self.encrypt(b"meta:opks", &serde_json::to_vec(opks)?)?;
        conn.execute(
            "INSERT OR REPLACE INTO account_meta (key, enc_value) VALUES ('opks', ?1)",
            params![enc],
        )?;
        Ok(())
    }

    pub fn set_meta(&self, key: &str, value: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let enc = self.encrypt(format!("meta:{key}").as_bytes(), value.as_bytes())?;
        conn.execute(
            "INSERT OR REPLACE INTO account_meta (key, enc_value) VALUES (?1, ?2)",
            params![key, enc],
        )?;
        Ok(())
    }

    pub fn get_meta(&self, key: &str) -> anyhow::Result<Option<String>> {
        let conn = self.conn.lock().unwrap();
        let blob: Option<Vec<u8>> = conn
            .query_row(
                "SELECT enc_value FROM account_meta WHERE key = ?1",
                params![key],
                |r| r.get(0),
            )
            .optional()?;
        match blob {
            Some(b) => {
                let pt = self.decrypt(format!("meta:{key}").as_bytes(), &b)?;
                Ok(Some(String::from_utf8(pt)?))
            }
            None => Ok(None),
        }
    }

    pub fn set_setting(&self, key: &str, value: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "INSERT OR REPLACE INTO settings (key, value) VALUES (?1, ?2)",
            params![key, value],
        )?;
        Ok(())
    }

    pub fn get_setting(&self, key: &str) -> anyhow::Result<Option<String>> {
        let conn = self.conn.lock().unwrap();
        Ok(conn
            .query_row("SELECT value FROM settings WHERE key = ?1", params![key], |r| r.get(0))
            .optional()?)
    }

    pub fn update_account_profile(&self, nickname: &str, avatar: &str) -> anyhow::Result<()> {
        {
            let conn = self.conn.lock().unwrap();
            let enc_nick = self.encrypt(b"meta:nickname", nickname.as_bytes())?;
            let enc_avatar = self.encrypt(b"meta:avatar", avatar.as_bytes())?;
            conn.execute(
                "INSERT OR REPLACE INTO account_meta (key, enc_value) VALUES ('nickname', ?1)",
                params![enc_nick],
            )?;
            conn.execute(
                "INSERT OR REPLACE INTO account_meta (key, enc_value) VALUES ('avatar', ?1)",
                params![enc_avatar],
            )?;
            conn.execute(
                "INSERT OR REPLACE INTO settings (key, value) VALUES ('nickname', ?1)",
                params![nickname],
            )?;
            conn.execute(
                "INSERT OR REPLACE INTO settings (key, value) VALUES ('avatar', ?1)",
                params![avatar],
            )?;
        }
        Ok(())
    }

    // ---- contacts -------------------------------------------------------
    pub fn upsert_contact(&self, c: &ContactRecord) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "INSERT INTO contacts (user_id, remark_name, nickname, ik_sign_pub, ik_dh_pub, safety_verified, key_changed_unacked, blocked, avatar, profile_group)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)
             ON CONFLICT(user_id) DO UPDATE SET
               remark_name = CASE WHEN excluded.remark_name != '' THEN excluded.remark_name ELSE contacts.remark_name END,
               nickname = CASE WHEN excluded.nickname != '' THEN excluded.nickname ELSE contacts.nickname END,
               ik_sign_pub = CASE WHEN length(excluded.ik_sign_pub) > 0 THEN excluded.ik_sign_pub ELSE contacts.ik_sign_pub END,
               ik_dh_pub = CASE WHEN length(excluded.ik_dh_pub) > 0 THEN excluded.ik_dh_pub ELSE contacts.ik_dh_pub END,
               blocked = excluded.blocked,
               avatar = CASE WHEN excluded.avatar != '' THEN excluded.avatar ELSE contacts.avatar END,
               profile_group = excluded.profile_group",
            params![
                c.user_id,
                c.remark_name,
                c.nickname,
                c.ik_sign_pub,
                c.ik_dh_pub,
                i32::from(c.safety_verified),
                i32::from(c.key_changed_unacked),
                i32::from(c.blocked),
                c.avatar,
                c.profile_group
            ],
        )?;
        Ok(())
    }

    pub fn get_contact(&self, user_id: &str) -> anyhow::Result<Option<ContactRecord>> {
        let conn = self.conn.lock().unwrap();
        let rec = conn
            .query_row(
                "SELECT user_id, remark_name, nickname, ik_sign_pub, ik_dh_pub, safety_verified, key_changed_unacked, blocked, avatar, profile_group
                 FROM contacts WHERE user_id = ?1",
                params![user_id],
                |r| {
                    Ok(ContactRecord {
                        user_id: r.get(0)?,
                        remark_name: r.get(1)?,
                        nickname: r.get(2)?,
                        ik_sign_pub: r.get(3)?,
                        ik_dh_pub: r.get(4)?,
                        safety_verified: r.get::<_, i32>(5)? != 0,
                        key_changed_unacked: r.get::<_, i32>(6)? != 0,
                        blocked: r.get::<_, i32>(7)? != 0,
                        avatar: r.get(8)?,
                        profile_group: r.get(9)?,
                    })
                },
            )
            .optional()?;
        Ok(rec)
    }

    pub fn list_contacts(&self) -> anyhow::Result<Vec<ContactRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT user_id, remark_name, nickname, ik_sign_pub, ik_dh_pub, safety_verified, key_changed_unacked, blocked, avatar, profile_group
             FROM contacts ORDER BY user_id",
        )?;
        let rows = stmt.query_map([], |r| {
            Ok(ContactRecord {
                user_id: r.get(0)?,
                remark_name: r.get(1)?,
                nickname: r.get(2)?,
                ik_sign_pub: r.get(3)?,
                ik_dh_pub: r.get(4)?,
                safety_verified: r.get::<_, i32>(5)? != 0,
                key_changed_unacked: r.get::<_, i32>(6)? != 0,
                blocked: r.get::<_, i32>(7)? != 0,
                avatar: r.get(8)?,
                profile_group: r.get(9)?,
            })
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn set_contact_verified(&self, user_id: &str, verified: bool) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE contacts SET safety_verified = ?2, key_changed_unacked = 0 WHERE user_id = ?1",
            params![user_id, i32::from(verified)],
        )?;
        Ok(())
    }

    pub fn update_contact_fields(
        &self,
        user_id: &str,
        remark: Option<&str>,
        blocked: Option<bool>,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        if let Some(r) = remark {
            conn.execute(
                "UPDATE contacts SET remark_name = ?2 WHERE user_id = ?1",
                params![user_id, r],
            )?;
        }
        if let Some(b) = blocked {
            conn.execute(
                "UPDATE contacts SET blocked = ?2 WHERE user_id = ?1",
                params![user_id, i32::from(b)],
            )?;
        }
        Ok(())
    }

    pub fn update_contact_profile(
        &self,
        user_id: &str,
        nickname: &str,
        avatar: &str,
        profile_group: &str,
    ) -> anyhow::Result<bool> {
        let conn = self.conn.lock().unwrap();
        let n = conn.execute(
            "UPDATE contacts SET nickname = CASE WHEN ?2 != '' THEN ?2 ELSE nickname END, avatar = ?3, profile_group = ?4 WHERE user_id = ?1",
            params![user_id, nickname, avatar, profile_group],
        )?;
        Ok(n > 0)
    }

    pub fn mark_contact_key_changed(&self, user_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE contacts SET key_changed_unacked = 1, safety_verified = 0 WHERE user_id = ?1",
            params![user_id],
        )?;
        Ok(())
    }

    pub fn upsert_profile(&self, user_id: &str, nickname: &str, avatar: Option<&str>) -> anyhow::Result<()> {
        if nickname.is_empty() && avatar.is_none() {
            return Ok(());
        }
        let conn = self.conn.lock().unwrap();
        match avatar {
            Some(av) => {
                conn.execute(
                    "INSERT INTO profiles (user_id, nickname, avatar) VALUES (?1, ?2, ?3)
                     ON CONFLICT(user_id) DO UPDATE SET
                       nickname = CASE WHEN excluded.nickname != '' THEN excluded.nickname ELSE profiles.nickname END,
                       avatar = excluded.avatar",
                    params![user_id, nickname, av],
                )?;
            }
            None => {
                conn.execute(
                    "INSERT INTO profiles (user_id, nickname) VALUES (?1, ?2)
                     ON CONFLICT(user_id) DO UPDATE SET
                       nickname = CASE WHEN excluded.nickname != '' THEN excluded.nickname ELSE profiles.nickname END",
                    params![user_id, nickname],
                )?;
            }
        }
        Ok(())
    }

    pub fn get_profile(&self, user_id: &str) -> anyhow::Result<String> {
        let conn = self.conn.lock().unwrap();
        Ok(conn
            .query_row(
                "SELECT nickname FROM profiles WHERE user_id = ?1",
                params![user_id],
                |r| r.get(0),
            )
            .optional()?
            .unwrap_or_default())
    }

    pub fn get_profile_avatar(&self, user_id: &str) -> anyhow::Result<String> {
        let conn = self.conn.lock().unwrap();
        Ok(conn
            .query_row(
                "SELECT avatar FROM profiles WHERE user_id = ?1",
                params![user_id],
                |r| r.get(0),
            )
            .optional()?
            .unwrap_or_default())
    }

    // ---- conversations --------------------------------------------------
    pub fn ensure_conversation(
        &self,
        conv_id: &str,
        conv_type: &str,
        peer_id: &str,
        title: &str,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "INSERT INTO conversations (conv_id, conv_type, peer_id, title, updated_at_ms)
             VALUES (?1, ?2, ?3, ?4, ?5)
             ON CONFLICT(conv_id) DO UPDATE SET
               title = CASE WHEN excluded.title != '' THEN excluded.title ELSE conversations.title END",
            params![conv_id, conv_type, peer_id, title, now_ms()],
        )?;
        Ok(())
    }

    pub fn set_conversation_title(&self, conv_id: &str, title: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE conversations SET title = ?2 WHERE conv_id = ?1",
            params![conv_id, title],
        )?;
        Ok(())
    }

    pub fn set_conversation_members(&self, conv_id: &str, members: &[String]) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE conversations SET member_ids_json = ?2 WHERE conv_id = ?1",
            params![conv_id, serde_json::to_string(members)?],
        )?;
        Ok(())
    }

    pub fn get_conversation(&self, conv_id: &str) -> anyhow::Result<Option<ConversationRecord>> {
        let conn = self.conn.lock().unwrap();
        Ok(read_conversation(&conn, conv_id)?)
    }

    pub fn list_conversations(&self) -> anyhow::Result<Vec<ConversationRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT conv_id, conv_type, peer_id, title, last_msg_preview, last_msg_at_ms,
                    unread_count, at_me_count, draft_text, is_pinned, is_muted, member_ids_json
             FROM conversations
             ORDER BY is_pinned DESC, last_msg_at_ms DESC, updated_at_ms DESC",
        )?;
        let rows = stmt.query_map([], map_conversation_row)?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn mark_conversation_read(&self, conv_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE conversations SET unread_count = 0, at_me_count = 0 WHERE conv_id = ?1",
            params![conv_id],
        )?;
        Ok(())
    }

    pub fn set_conversation_flags(
        &self,
        conv_id: &str,
        pinned: Option<bool>,
        muted: Option<bool>,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        if let Some(p) = pinned {
            conn.execute(
                "UPDATE conversations SET is_pinned = ?2 WHERE conv_id = ?1",
                params![conv_id, i32::from(p)],
            )?;
        }
        if let Some(m) = muted {
            conn.execute(
                "UPDATE conversations SET is_muted = ?2 WHERE conv_id = ?1",
                params![conv_id, i32::from(m)],
            )?;
        }
        Ok(())
    }

    pub fn save_draft(&self, conv_id: &str, text: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE conversations SET draft_text = ?2 WHERE conv_id = ?1",
            params![conv_id, text],
        )?;
        Ok(())
    }

    pub fn delete_conversation(&self, conv_id: &str) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        tx.execute("DELETE FROM messages WHERE conv_id = ?1", params![conv_id])?;
        tx.execute("DELETE FROM attachments WHERE conv_id = ?1", params![conv_id])?;
        tx.execute("DELETE FROM conversations WHERE conv_id = ?1", params![conv_id])?;
        tx.execute("DELETE FROM messages_fts WHERE rowid NOT IN (SELECT local_id FROM messages)", [])?;
        tx.commit()?;
        Ok(())
    }

    pub fn touch_conversation(
        &self,
        conv_id: &str,
        preview: &str,
        at_ms: i64,
        inc_unread: bool,
        inc_at_me: bool,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE conversations SET
               last_msg_preview = ?2,
               last_msg_at_ms = ?3,
               unread_count = unread_count + ?4,
               at_me_count = at_me_count + ?5,
               updated_at_ms = ?6
             WHERE conv_id = ?1",
            params![
                conv_id,
                preview,
                at_ms,
                i32::from(inc_unread),
                i32::from(inc_at_me),
                at_ms
            ],
        )?;
        Ok(())
    }

    pub fn preview_for_conv(&self, conv_id: &str) -> anyhow::Result<(String, i64)> {
        let conn = self.conn.lock().unwrap();
        let row: Option<(String, i64)> = conn
            .query_row(
                "SELECT last_msg_preview, last_msg_at_ms FROM conversations WHERE conv_id = ?1",
                params![conv_id],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .optional()?;
        Ok(row.unwrap_or_default())
    }

    // ---- messages -------------------------------------------------------
    fn index_text_tx(&self, tx: &Transaction, local_id: i64, text: &str) -> anyhow::Result<()> {
        let tokens = hash_trigrams(&self.search_key, text);
        tx.execute("DELETE FROM messages_fts WHERE rowid = ?1", params![local_id])?;
        if !tokens.is_empty() {
            tx.execute(
                "INSERT INTO messages_fts (rowid, tokens) VALUES (?1, ?2)",
                params![local_id, tokens],
            )?;
        }
        Ok(())
    }

    fn insert_message_tx(
        &self,
        tx: &Transaction,
        msg: &StoredMessage,
        preview: &str,
        inc_unread: bool,
        inc_at_me: bool,
    ) -> anyhow::Result<i64> {
        let enc = self.encrypt(
            format!("msg:{}", msg.msg_uuid).as_bytes(),
            msg.content_json.as_bytes(),
        )?;
        tx.execute(
            "INSERT OR IGNORE INTO messages
             (msg_uuid, conv_id, sender_id, sender_name, msg_type, enc_content, reply_to_msg_uuid,
              send_status, created_at_ms, is_revoked, attachment_id)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)",
            params![
                msg.msg_uuid,
                msg.conv_id,
                msg.sender_id,
                msg.sender_name,
                msg.msg_type,
                enc,
                msg.reply_to_msg_uuid,
                msg.send_status,
                msg.created_at_ms,
                i32::from(msg.is_revoked),
                msg.attachment_id
            ],
        )?;
        let local_id: i64 = tx.query_row(
            "SELECT local_id FROM messages WHERE msg_uuid = ?1",
            params![msg.msg_uuid],
            |r| r.get(0),
        )?;
        let text_for_index = serde_json::from_str::<serde_json::Value>(&msg.content_json)
            .ok()
            .and_then(|v| v.get("text").and_then(|t| t.as_str()).map(|s| s.to_string()))
            .unwrap_or_default();
        self.index_text_tx(tx, local_id, &text_for_index)?;
        tx.execute(
            "UPDATE conversations SET
               last_msg_preview = ?2,
               last_msg_at_ms = ?3,
               unread_count = unread_count + ?4,
               at_me_count = at_me_count + ?5,
               updated_at_ms = ?3
             WHERE conv_id = ?1",
            params![
                msg.conv_id,
                preview,
                msg.created_at_ms,
                i32::from(inc_unread),
                i32::from(inc_at_me)
            ],
        )?;
        Ok(local_id)
    }

    pub fn insert_message(
        &self,
        msg: &StoredMessage,
        preview: &str,
        inc_unread: bool,
        inc_at_me: bool,
    ) -> anyhow::Result<i64> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        let id = self.insert_message_tx(&tx, msg, preview, inc_unread, inc_at_me)?;
        tx.commit()?;
        Ok(id)
    }

    pub fn load_ratchet_session(&self, peer_id: &str) -> anyhow::Result<Option<DoubleRatchetSession>> {        let conn = self.conn.lock().unwrap();
        let blob: Option<Vec<u8>> = conn
            .query_row(
                "SELECT enc_session FROM ratchet_sessions WHERE peer_id = ?1",
                params![peer_id],
                |r| r.get(0),
            )
            .optional()?;
        let Some(b) = blob else {
            return Ok(None);
        };
        let pt = self.decrypt(format!("ratchet:{peer_id}").as_bytes(), &b)?;
        Ok(Some(serde_json::from_slice(&pt)?))
    }

    /// Persists an advanced ratchet state for a control message (no visible row).
    pub fn save_ratchet_session(
        &self,
        peer_id: &str,
        session: &DoubleRatchetSession,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let sess_json = serde_json::to_vec(session)?;
        let enc = self.encrypt(format!("ratchet:{peer_id}").as_bytes(), &sess_json)?;
        conn.execute(
            "INSERT INTO ratchet_sessions (peer_id, enc_session, updated_at_ms) VALUES (?1, ?2, ?3)
             ON CONFLICT(peer_id) DO UPDATE SET enc_session = excluded.enc_session, updated_at_ms = excluded.updated_at_ms",
            params![peer_id, enc, now_ms()],
        )?;
        Ok(())
    }

    /// Atomically persists message + updated Double Ratchet session + conversation preview.
    pub fn commit_message_and_ratchet(
        &self,
        peer_id: &str,
        session: &DoubleRatchetSession,
        msg: &StoredMessage,
        preview: &str,
        inc_unread: bool,
        inc_at_me: bool,
    ) -> anyhow::Result<i64> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        let sess_json = serde_json::to_vec(session)?;
        let enc_sess = self.encrypt(format!("ratchet:{peer_id}").as_bytes(), &sess_json)?;
        tx.execute(
            "INSERT INTO ratchet_sessions (peer_id, enc_session, updated_at_ms) VALUES (?1, ?2, ?3)
             ON CONFLICT(peer_id) DO UPDATE SET enc_session = excluded.enc_session, updated_at_ms = excluded.updated_at_ms",
            params![peer_id, enc_sess, now_ms()],
        )?;
        let id = self.insert_message_tx(&tx, msg, preview, inc_unread, inc_at_me)?;
        tx.commit()?;
        Ok(id)
    }

    /// Atomically persists a received group message together with the advanced SenderKey chain.
    pub fn commit_group_message(
        &self,
        record: Option<&SenderKeyRecord>,
        msg: &StoredMessage,
        preview: &str,
        inc_unread: bool,
        inc_at_me: bool,
    ) -> anyhow::Result<i64> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        if let Some(rec) = record {
            let aad = format!("{}:{}", rec.group_id, rec.sender_id);
            let enc = self.encrypt(aad.as_bytes(), &serde_json::to_vec(rec)?)?;
            tx.execute(
                "INSERT OR REPLACE INTO peer_sender_keys (group_id, sender_id, epoch, enc_record) VALUES (?1, ?2, ?3, ?4)",
                params![rec.group_id, rec.sender_id, rec.epoch as i64, enc],
            )?;
        }
        let id = self.insert_message_tx(&tx, msg, preview, inc_unread, inc_at_me)?;
        tx.commit()?;
        Ok(id)
    }

    /// Atomically persists an outgoing group message together with the advanced
    /// own SenderKey chain, so a crash can never desynchronise the chain silently.
    pub fn commit_outgoing_group_message(
        &self,
        sk: &SenderKeyState,
        msg: &StoredMessage,
        preview: &str,
    ) -> anyhow::Result<i64> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        let enc = self.encrypt(
            format!("mysk:{}", sk.group_id).as_bytes(),
            &serde_json::to_vec(sk)?,
        )?;
        tx.execute(
            "INSERT OR REPLACE INTO my_sender_keys (group_id, epoch, enc_state) VALUES (?1, ?2, ?3)",
            params![sk.group_id, sk.epoch as i64, enc],
        )?;
        let id = self.insert_message_tx(&tx, msg, preview, false, false)?;
        tx.commit()?;
        Ok(id)
    }

    pub fn set_message_attachment(&self, msg_uuid: &str, attachment_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE messages SET attachment_id = ?2 WHERE msg_uuid = ?1",
            params![msg_uuid, attachment_id],
        )?;
        Ok(())
    }

    pub fn update_message_status(&self, msg_uuid: &str, status: &str) -> anyhow::Result<()> {        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE messages SET send_status = ?2 WHERE msg_uuid = ?1",
            params![msg_uuid, status],
        )?;
        Ok(())
    }

    pub fn update_message_content(&self, msg_uuid: &str, content_json: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let enc = self.encrypt(format!("msg:{msg_uuid}").as_bytes(), content_json.as_bytes())?;
        conn.execute(
            "UPDATE messages SET enc_content = ?2 WHERE msg_uuid = ?1",
            params![msg_uuid, enc],
        )?;
        Ok(())
    }

    pub fn mark_message_revoked(&self, _msg_uuid: &str) -> anyhow::Result<()> {
        anyhow::bail!("已移除消息撤回功能")
    }

    pub fn get_message(&self, msg_uuid: &str) -> anyhow::Result<Option<StoredMessage>> {
        let conn = self.conn.lock().unwrap();
        let row: Option<(i64, String, String, String, String, String, Vec<u8>, Option<String>, String, i64, i32, Option<String>)> = conn
            .query_row(
                "SELECT local_id, msg_uuid, conv_id, sender_id, sender_name, msg_type, enc_content,
                        reply_to_msg_uuid, send_status, created_at_ms, is_revoked, attachment_id
                 FROM messages WHERE msg_uuid = ?1",
                params![msg_uuid],
                |r| {
                    Ok((
                        r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?, r.get(5)?, r.get(6)?,
                        r.get(7)?, r.get(8)?, r.get(9)?, r.get(10)?, r.get(11)?,
                    ))
                },
            )
            .optional()?;
        let Some((local_id, msg_uuid, conv_id, sender_id, sender_name, msg_type, enc, reply_to, status, created, revoked, attachment_id)) = row else {
            return Ok(None);
        };
        let content = String::from_utf8(self.decrypt(format!("msg:{msg_uuid}").as_bytes(), &enc)?)?;
        Ok(Some(StoredMessage {
            local_id,
            msg_uuid,
            conv_id,
            sender_id,
            sender_name,
            msg_type,
            content_json: content,
            reply_to_msg_uuid: reply_to,
            send_status: status,
            created_at_ms: created,
            is_revoked: revoked != 0,
            attachment_id,
        }))
    }

    pub fn list_messages(
        &self,
        conv_id: &str,
        before_local_id: i64,
        limit: usize,
    ) -> anyhow::Result<(Vec<StoredMessage>, bool)> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT local_id, msg_uuid, conv_id, sender_id, sender_name, msg_type, enc_content,
                    reply_to_msg_uuid, send_status, created_at_ms, is_revoked, attachment_id
             FROM messages
             WHERE conv_id = ?1 AND (?2 = 0 OR local_id < ?2)
             ORDER BY local_id DESC LIMIT ?3",
        )?;
        let rows = stmt.query_map(params![conv_id, before_local_id, (limit + 1) as i64], |r| {
            Ok((
                r.get::<_, i64>(0)?,
                r.get::<_, String>(1)?,
                r.get::<_, String>(2)?,
                r.get::<_, String>(3)?,
                r.get::<_, String>(4)?,
                r.get::<_, String>(5)?,
                r.get::<_, Vec<u8>>(6)?,
                r.get::<_, Option<String>>(7)?,
                r.get::<_, String>(8)?,
                r.get::<_, i64>(9)?,
                r.get::<_, i32>(10)? != 0,
                r.get::<_, Option<String>>(11)?,
            ))
        })?;
        let mut out = Vec::new();
        for row in rows {
            let (local_id, msg_uuid, conv_id, sender_id, sender_name, msg_type, enc, reply_to, status, created, revoked, attachment_id) = row?;
            let content =
                String::from_utf8(self.decrypt(format!("msg:{msg_uuid}").as_bytes(), &enc)?)?;
            out.push(StoredMessage {
                local_id,
                msg_uuid,
                conv_id,
                sender_id,
                sender_name,
                msg_type,
                content_json: content,
                reply_to_msg_uuid: reply_to,
                send_status: status,
                created_at_ms: created,
                is_revoked: revoked,
                attachment_id,
            });
        }
        let has_more = out.len() > limit;
        out.truncate(limit);
        out.reverse();
        Ok((out, has_more))
    }

    pub fn delete_messages(&self, msg_uuids: &[String]) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        for uuid in msg_uuids {
            let local_id: Option<i64> = tx
                .query_row(
                    "SELECT local_id FROM messages WHERE msg_uuid = ?1",
                    params![uuid],
                    |r| r.get(0),
                )
                .optional()?;
            if let Some(id) = local_id {
                tx.execute("DELETE FROM messages_fts WHERE rowid = ?1", params![id])?;
            }
            tx.execute("DELETE FROM messages WHERE msg_uuid = ?1", params![uuid])?;
            tx.execute("DELETE FROM attachments WHERE msg_uuid = ?1", params![uuid])?;
        }
        tx.commit()?;
        Ok(())
    }

    pub fn list_pending_outbox(&self) -> anyhow::Result<Vec<(String, String, i32, String, u64, Vec<u8>)>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT msg_uuid, conv_id, target_type, target_id, epoch, wire FROM outbox ORDER BY created_at_ms ASC",
        )?;
        let rows = stmt.query_map([], |r| {
            Ok((
                r.get(0)?,
                r.get(1)?,
                r.get(2)?,
                r.get(3)?,
                r.get::<_, i64>(4)? as u64,
                r.get(5)?,
            ))
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn add_outbox(
        &self,
        msg_uuid: &str,
        conv_id: &str,
        target_type: i32,
        target_id: &str,
        epoch: u64,
        wire: &[u8],
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "INSERT OR REPLACE INTO outbox (msg_uuid, conv_id, target_type, target_id, epoch, wire, created_at_ms)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)",
            params![msg_uuid, conv_id, target_type, target_id, epoch as i64, wire, now_ms()],
        )?;
        Ok(())
    }

    pub fn remove_outbox(&self, msg_uuid: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute("DELETE FROM outbox WHERE msg_uuid = ?1", params![msg_uuid])?;
        Ok(())
    }

    /// Persist a group ciphertext whose sender key has not arrived yet.
    pub fn add_pending_group(
        &self,
        group_id: &str,
        sender_id: &str,
        msg_uuid: &str,
        payload: &[u8],
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "INSERT OR REPLACE INTO pending_group_inbox
                (msg_uuid, group_id, sender_id, payload, created_at_ms)
             VALUES (?1, ?2, ?3, ?4, ?5)",
            params![msg_uuid, group_id, sender_id, payload, now_ms()],
        )?;
        Ok(())
    }

    /// Atomically drain deferred ciphertext for one (group, sender) pair.
    pub fn take_pending_group(
        &self,
        group_id: &str,
        sender_id: &str,
    ) -> anyhow::Result<Vec<(String, Vec<u8>)>> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        let rows = {
            let mut stmt = tx.prepare(
                "SELECT msg_uuid, payload FROM pending_group_inbox
                 WHERE group_id = ?1 AND sender_id = ?2 ORDER BY created_at_ms ASC",
            )?;
            let mapped = stmt.query_map(params![group_id, sender_id], |r| {
                Ok((r.get::<_, String>(0)?, r.get::<_, Vec<u8>>(1)?))
            })?;
            let mut out = Vec::new();
            for row in mapped {
                out.push(row?);
            }
            out
        };
        tx.execute(
            "DELETE FROM pending_group_inbox WHERE group_id = ?1 AND sender_id = ?2",
            params![group_id, sender_id],
        )?;
        tx.commit()?;
        Ok(rows)
    }

    // ---- groups ---------------------------------------------------------
    pub fn save_group_state(&self, state: &GroupState) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let enc = self.encrypt(
            format!("group:{}", state.group_id).as_bytes(),
            &serde_json::to_vec(state)?,
        )?;
        conn.execute(
            "INSERT OR REPLACE INTO group_states (group_id, epoch, enc_state) VALUES (?1, ?2, ?3)",
            params![state.group_id, state.epoch as i64, enc],
        )?;
        Ok(())
    }

    pub fn load_group_state(&self, group_id: &str) -> anyhow::Result<Option<GroupState>> {
        let conn = self.conn.lock().unwrap();
        let blob: Option<Vec<u8>> = conn
            .query_row(
                "SELECT enc_state FROM group_states WHERE group_id = ?1",
                params![group_id],
                |r| r.get(0),
            )
            .optional()?;
        let Some(b) = blob else { return Ok(None) };
        let pt = self.decrypt(format!("group:{group_id}").as_bytes(), &b)?;
        Ok(Some(serde_json::from_slice(&pt)?))
    }

    pub fn list_group_states(&self) -> anyhow::Result<Vec<GroupState>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare("SELECT group_id, enc_state FROM group_states ORDER BY group_id")?;
        let rows = stmt.query_map([], |r| Ok((r.get::<_, String>(0)?, r.get::<_, Vec<u8>>(1)?)))?;
        let mut out = Vec::new();
        for row in rows {
            let (gid, blob) = row?;
            let pt = self.decrypt(format!("group:{gid}").as_bytes(), &blob)?;
            out.push(serde_json::from_slice(&pt)?);
        }
        Ok(out)
    }

    pub fn delete_group(&self, group_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute("DELETE FROM group_states WHERE group_id = ?1", params![group_id])?;
        conn.execute("DELETE FROM group_prefs WHERE group_id = ?1", params![group_id])?;
        conn.execute("DELETE FROM my_sender_keys WHERE group_id = ?1", params![group_id])?;
        conn.execute("DELETE FROM peer_sender_keys WHERE group_id = ?1", params![group_id])?;
        conn.execute(
            "DELETE FROM pending_group_inbox WHERE group_id = ?1",
            params![group_id],
        )?;
        Ok(())
    }

    pub fn save_group_prefs(&self, group_id: &str, prefs: &GroupPrefs) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "INSERT OR REPLACE INTO group_prefs (group_id, my_alias, muted, pinned) VALUES (?1, ?2, ?3, ?4)",
            params![group_id, prefs.my_alias, i32::from(prefs.muted), i32::from(prefs.pinned)],
        )?;
        Ok(())
    }

    pub fn get_group_prefs(&self, group_id: &str) -> anyhow::Result<GroupPrefs> {
        let conn = self.conn.lock().unwrap();
        Ok(conn
            .query_row(
                "SELECT my_alias, muted, pinned FROM group_prefs WHERE group_id = ?1",
                params![group_id],
                |r| {
                    Ok(GroupPrefs {
                        my_alias: r.get(0)?,
                        muted: r.get::<_, i32>(1)? != 0,
                        pinned: r.get::<_, i32>(2)? != 0,
                    })
                },
            )
            .optional()?
            .unwrap_or_default())
    }

    pub fn save_my_sender_key(&self, sk: &SenderKeyState) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let enc = self.encrypt(
            format!("mysk:{}", sk.group_id).as_bytes(),
            &serde_json::to_vec(sk)?,
        )?;
        conn.execute(
            "INSERT OR REPLACE INTO my_sender_keys (group_id, epoch, enc_state) VALUES (?1, ?2, ?3)",
            params![sk.group_id, sk.epoch as i64, enc],
        )?;
        Ok(())
    }

    pub fn load_my_sender_key(&self, group_id: &str) -> anyhow::Result<Option<SenderKeyState>> {
        let conn = self.conn.lock().unwrap();
        let row: Option<(i64, Vec<u8>)> = conn
            .query_row(
                "SELECT epoch, enc_state FROM my_sender_keys WHERE group_id = ?1",
                params![group_id],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .optional()?;
        let Some((_epoch, b)) = row else { return Ok(None) };
        let pt = self.decrypt(format!("mysk:{group_id}").as_bytes(), &b)?;
        Ok(Some(serde_json::from_slice(&pt)?))
    }

    pub fn delete_my_sender_key(&self, group_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute("DELETE FROM my_sender_keys WHERE group_id = ?1", params![group_id])?;
        Ok(())
    }

    pub fn save_peer_sender_key(&self, rec: &SenderKeyRecord) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let aad = format!("{}:{}", rec.group_id, rec.sender_id);
        let enc = self.encrypt(aad.as_bytes(), &serde_json::to_vec(rec)?)?;
        conn.execute(
            "INSERT OR REPLACE INTO peer_sender_keys (group_id, sender_id, epoch, enc_record) VALUES (?1, ?2, ?3, ?4)",
            params![rec.group_id, rec.sender_id, rec.epoch as i64, enc],
        )?;
        Ok(())
    }

    pub fn load_peer_sender_key(
        &self,
        group_id: &str,
        sender_id: &str,
    ) -> anyhow::Result<Option<SenderKeyRecord>> {
        let conn = self.conn.lock().unwrap();
        let blob: Option<Vec<u8>> = conn
            .query_row(
                "SELECT enc_record FROM peer_sender_keys WHERE group_id = ?1 AND sender_id = ?2",
                params![group_id, sender_id],
                |r| r.get(0),
            )
            .optional()?;
        let Some(b) = blob else { return Ok(None) };
        let aad = format!("{group_id}:{sender_id}");
        let pt = self.decrypt(aad.as_bytes(), &b)?;
        Ok(Some(serde_json::from_slice(&pt)?))
    }

    pub fn delete_peer_sender_keys(&self, group_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute("DELETE FROM peer_sender_keys WHERE group_id = ?1", params![group_id])?;
        Ok(())
    }

    /// Keeps peer Sender Key records that already belong to the new (or a newer)
    /// epoch, so a key distribution racing ahead of the GroupState push is not
    /// wiped and later forced into a re-request.
    pub fn delete_peer_sender_keys_before(&self, group_id: &str, epoch: u64) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "DELETE FROM peer_sender_keys WHERE group_id = ?1 AND epoch < ?2",
            params![group_id, epoch as i64],
        )?;
        Ok(())
    }

    pub fn mark_group_left(&self, group_id: &str) -> anyhow::Result<()> {
        self.set_setting(&format!("left_group:{group_id}"), "1")
    }

    pub fn is_group_left(&self, group_id: &str) -> anyhow::Result<bool> {
        Ok(self
            .get_setting(&format!("left_group:{group_id}"))?
            .is_some())
    }

    // ---- attachments ----------------------------------------------------
    pub fn insert_attachment(&self, a: &AttachmentRecord) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let keys = serde_json::json!({
            "file_key": hex::encode(a.file_key),
            "base_nonce": hex::encode(a.base_nonce),
            "thumb_file_key": a.thumb_file_key.map(hex::encode),
            "thumb_base_nonce": a.thumb_base_nonce.map(hex::encode),
            "file_name": a.file_name,
            "mime_type": a.mime_type,
            "local_path": a.local_path,
            "thumb_path": a.thumb_path,
            "thumb_blob_id": a.thumb_blob_id,
            "thumb_size": a.thumb_size,
            "width": a.width,
            "height": a.height,
            "is_image": a.is_image,
            "error": a.error,
        });
        let enc = self.encrypt(
            format!("att:{}", a.attachment_id).as_bytes(),
            &serde_json::to_vec(&keys)?,
        )?;
        conn.execute(
            "INSERT OR REPLACE INTO attachments
             (attachment_id, msg_uuid, conv_id, blob_id, upload_id, file_size, chunk_size, total_chunks,
              plaintext_sha256, enc_keys, enc_meta, transfer_state, transferred_bytes, chunk_bitmap,
              is_mine, created_at_ms)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, X'', ?11, ?12, ?13, ?14, ?15)",
            params![
                a.attachment_id,
                a.msg_uuid,
                a.conv_id,
                a.blob_id,
                a.upload_id,
                a.file_size as i64,
                a.chunk_size as i64,
                a.total_chunks as i64,
                a.plaintext_sha256,
                enc,
                a.transfer_state,
                a.transferred_bytes as i64,
                a.chunk_bitmap,
                i32::from(a.is_mine),
                a.created_at_ms
            ],
        )?;
        Ok(())
    }

    pub fn get_attachment(&self, attachment_id: &str) -> anyhow::Result<Option<AttachmentRecord>> {
        let conn = self.conn.lock().unwrap();
        let row = conn
            .query_row(
                "SELECT attachment_id, msg_uuid, conv_id, blob_id, upload_id, file_size, chunk_size,
                        total_chunks, plaintext_sha256, enc_keys, transfer_state, transferred_bytes,
                        chunk_bitmap, is_mine, created_at_ms
                 FROM attachments WHERE attachment_id = ?1",
                params![attachment_id],
                |r| {
                    Ok((
                        r.get::<_, String>(0)?,
                        r.get::<_, String>(1)?,
                        r.get::<_, String>(2)?,
                        r.get::<_, String>(3)?,
                        r.get::<_, String>(4)?,
                        r.get::<_, i64>(5)? as u64,
                        r.get::<_, i64>(6)? as u32,
                        r.get::<_, i64>(7)? as u32,
                        r.get::<_, String>(8)?,
                        r.get::<_, Vec<u8>>(9)?,
                        r.get::<_, String>(10)?,
                        r.get::<_, i64>(11)? as u64,
                        r.get::<_, Vec<u8>>(12)?,
                        r.get::<_, i32>(13)? != 0,
                        r.get::<_, i64>(14)?,
                    ))
                },
            )
            .optional()?;
        let Some((
            attachment_id,
            msg_uuid,
            conv_id,
            blob_id,
            upload_id,
            file_size,
            chunk_size,
            total_chunks,
            plaintext_sha256,
            enc_keys,
            transfer_state,
            transferred_bytes,
            chunk_bitmap,
            is_mine,
            created_at_ms,
        )) = row
        else {
            return Ok(None);
        };
        let pt = self.decrypt(format!("att:{attachment_id}").as_bytes(), &enc_keys)?;
        let v: serde_json::Value = serde_json::from_slice(&pt)?;
        let mut file_key = [0u8; 32];
        let mut base_nonce = [0u8; 12];
        hex::decode(v["file_key"].as_str().unwrap_or(""))
            .unwrap_or_default()
            .iter()
            .take(32)
            .enumerate()
            .for_each(|(i, b)| file_key[i] = *b);
        hex::decode(v["base_nonce"].as_str().unwrap_or(""))
            .unwrap_or_default()
            .iter()
            .take(12)
            .enumerate()
            .for_each(|(i, b)| base_nonce[i] = *b);
        let thumb_file_key = v["thumb_file_key"].as_str().and_then(|s| {
            let b = hex::decode(s).ok()?;
            let mut a = [0u8; 32];
            if b.len() == 32 {
                a.copy_from_slice(&b);
                Some(a)
            } else {
                None
            }
        });
        let thumb_base_nonce = v["thumb_base_nonce"].as_str().and_then(|s| {
            let b = hex::decode(s).ok()?;
            let mut a = [0u8; 12];
            if b.len() == 12 {
                a.copy_from_slice(&b);
                Some(a)
            } else {
                None
            }
        });
        Ok(Some(AttachmentRecord {
            attachment_id,
            msg_uuid,
            conv_id,
            blob_id,
            upload_id,
            file_name: v["file_name"].as_str().unwrap_or_default().to_string(),
            file_size,
            mime_type: v["mime_type"].as_str().unwrap_or_default().to_string(),
            file_key,
            base_nonce,
            chunk_size,
            total_chunks,
            plaintext_sha256,
            local_path: v["local_path"].as_str().unwrap_or_default().to_string(),
            thumb_path: v["thumb_path"].as_str().unwrap_or_default().to_string(),
            thumb_blob_id: v["thumb_blob_id"].as_str().unwrap_or_default().to_string(),
            thumb_file_key,
            thumb_base_nonce,
            thumb_size: v["thumb_size"].as_u64().unwrap_or(0),
            width: v["width"].as_u64().unwrap_or(0) as u32,
            height: v["height"].as_u64().unwrap_or(0) as u32,
            is_image: v["is_image"].as_bool().unwrap_or(false),
            transfer_state,
            transferred_bytes,
            chunk_bitmap,
            is_mine,
            error: v["error"].as_str().unwrap_or_default().to_string(),
            created_at_ms,
        }))
    }

    pub fn update_attachment_state(
        &self,
        attachment_id: &str,
        state: &str,
        error: &str,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let row: Option<Vec<u8>> = conn
            .query_row(
                "SELECT enc_keys FROM attachments WHERE attachment_id = ?1",
                params![attachment_id],
                |r| r.get(0),
            )
            .optional()?;
        let Some(enc) = row else { return Ok(()) };
        let pt = self.decrypt(format!("att:{attachment_id}").as_bytes(), &enc)?;
        let mut v: serde_json::Value = serde_json::from_slice(&pt)?;
        v["error"] = serde_json::Value::String(error.to_string());
        let new_enc = self.encrypt(
            format!("att:{attachment_id}").as_bytes(),
            &serde_json::to_vec(&v)?,
        )?;
        conn.execute(
            "UPDATE attachments SET transfer_state = ?2, enc_keys = ?3 WHERE attachment_id = ?1",
            params![attachment_id, state, new_enc],
        )?;
        Ok(())
    }

    pub fn update_attachment_progress(
        &self,
        attachment_id: &str,
        transferred: u64,
        bitmap: Option<&[u8]>,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        if let Some(bm) = bitmap {
            conn.execute(
                "UPDATE attachments SET transferred_bytes = ?2, chunk_bitmap = ?3 WHERE attachment_id = ?1",
                params![attachment_id, transferred as i64, bm],
            )?;
        } else {
            conn.execute(
                "UPDATE attachments SET transferred_bytes = ?2 WHERE attachment_id = ?1",
                params![attachment_id, transferred as i64],
            )?;
        }
        Ok(())
    }

    pub fn update_attachment_paths(
        &self,
        attachment_id: &str,
        local_path: &str,
        thumb_path: &str,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let row: Option<Vec<u8>> = conn
            .query_row(
                "SELECT enc_keys FROM attachments WHERE attachment_id = ?1",
                params![attachment_id],
                |r| r.get(0),
            )
            .optional()?;
        let Some(enc) = row else { return Ok(()) };
        let pt = self.decrypt(format!("att:{attachment_id}").as_bytes(), &enc)?;
        let mut v: serde_json::Value = serde_json::from_slice(&pt)?;
        if !local_path.is_empty() {
            v["local_path"] = serde_json::Value::String(local_path.to_string());
        }
        if !thumb_path.is_empty() {
            v["thumb_path"] = serde_json::Value::String(thumb_path.to_string());
        }
        let new_enc = self.encrypt(
            format!("att:{attachment_id}").as_bytes(),
            &serde_json::to_vec(&v)?,
        )?;
        conn.execute(
            "UPDATE attachments SET enc_keys = ?2 WHERE attachment_id = ?1",
            params![attachment_id, new_enc],
        )?;
        Ok(())
    }

    pub fn update_attachment_sha256(
        &self,
        attachment_id: &str,
        sha256: &str,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE attachments SET plaintext_sha256 = ?2 WHERE attachment_id = ?1",
            params![attachment_id, sha256],
        )?;
        Ok(())
    }

    pub fn update_attachment_blob(
        &self,
        attachment_id: &str,
        blob_id: &str,
        upload_id: &str,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE attachments SET blob_id = ?2, upload_id = ?3 WHERE attachment_id = ?1",
            params![attachment_id, blob_id, upload_id],
        )?;
        Ok(())
    }

    pub fn update_attachment_thumb(
        &self,
        attachment_id: &str,
        blob_id: &str,
        file_key: [u8; 32],
        base_nonce: [u8; 12],
        thumb_size: u64,
    ) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        let row: Option<Vec<u8>> = conn
            .query_row(
                "SELECT enc_keys FROM attachments WHERE attachment_id = ?1",
                params![attachment_id],
                |r| r.get(0),
            )
            .optional()?;
        let Some(enc) = row else { return Ok(()) };
        let pt = self.decrypt(format!("att:{attachment_id}").as_bytes(), &enc)?;
        let mut v: serde_json::Value = serde_json::from_slice(&pt)?;
        v["thumb_blob_id"] = serde_json::Value::String(blob_id.to_string());
        v["thumb_file_key"] = serde_json::Value::String(hex::encode(file_key));
        v["thumb_base_nonce"] = serde_json::Value::String(hex::encode(base_nonce));
        v["thumb_size"] = serde_json::Value::Number(thumb_size.into());
        let new_enc = self.encrypt(
            format!("att:{attachment_id}").as_bytes(),
            &serde_json::to_vec(&v)?,
        )?;
        conn.execute(
            "UPDATE attachments SET enc_keys = ?2 WHERE attachment_id = ?1",
            params![attachment_id, new_enc],
        )?;
        Ok(())
    }

    pub fn list_attachments(
        &self,
        conv_id: Option<&str>,
    ) -> anyhow::Result<Vec<AttachmentRecord>> {
        let ids: Vec<String> = {
            let conn = self.conn.lock().unwrap();
            let (sql, bind): (&str, Option<&str>) = match conv_id {
                Some(c) => (
                    "SELECT attachment_id FROM attachments WHERE conv_id = ?1 ORDER BY created_at_ms DESC",
                    Some(c),
                ),
                None => (
                    "SELECT attachment_id FROM attachments ORDER BY created_at_ms DESC",
                    None,
                ),
            };
            let mut stmt = conn.prepare(sql)?;
            let mut rows = match bind {
                Some(c) => stmt.query(params![c])?,
                None => stmt.query([])?,
            };
            let mut out = Vec::new();
            while let Some(row) = rows.next()? {
                out.push(row.get::<_, String>(0)?);
            }
            out
        };
        let mut out = Vec::new();
        for id in ids {
            if let Some(a) = self.get_attachment(&id)? {
                out.push(a);
            }
        }
        Ok(out)
    }

    pub fn list_unfinished_attachments(&self) -> anyhow::Result<Vec<AttachmentRecord>> {
        let ids: Vec<String> = {
            let conn = self.conn.lock().unwrap();
            let mut stmt = conn.prepare(
                "SELECT attachment_id FROM attachments WHERE transfer_state IN ('Pending','Active','Paused')",
            )?;
            let rows = stmt.query_map([], |r| r.get(0))?;
            let mut out = Vec::new();
            for r in rows {
                out.push(r?);
            }
            out
        };
        let mut out = Vec::new();
        for id in ids {
            if let Some(a) = self.get_attachment(&id)? {
                out.push(a);
            }
        }
        Ok(out)
    }

    pub fn attachment_for_message(&self, msg_uuid: &str) -> anyhow::Result<Option<AttachmentRecord>> {
        let id: Option<String> = {
            let conn = self.conn.lock().unwrap();
            conn.query_row(
                "SELECT attachment_id FROM attachments WHERE msg_uuid = ?1",
                params![msg_uuid],
                |r| r.get(0),
            )
            .optional()?
        };
        match id {
            Some(id) => self.get_attachment(&id),
            None => Ok(None),
        }
    }

    // ---- search ---------------------------------------------------------
    pub fn search_message_ids(&self, query: &str, limit: usize) -> anyhow::Result<Vec<i64>> {
        let q = query.trim();
        if q.is_empty() {
            return Ok(Vec::new());
        }
        if let Some(phrase) = query_phrase(&self.search_key, q) {
            let conn = self.conn.lock().unwrap();
            let mut stmt = conn.prepare(
                "SELECT rowid FROM messages_fts WHERE messages_fts MATCH ?1 LIMIT ?2",
            )?;
            let rows = stmt.query_map(params![phrase, limit as i64], |r| r.get(0))?;
            let mut ids = Vec::new();
            for r in rows {
                ids.push(r?);
            }
            if !ids.is_empty() {
                return Ok(ids);
            }
        }
        // 1–2 character queries (or FTS misses): bounded plaintext scan.
        let needle = q.to_lowercase();
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT local_id, msg_uuid, enc_content FROM messages ORDER BY local_id DESC LIMIT 2000",
        )?;
        let rows = stmt.query_map([], |r| {
            Ok((r.get::<_, i64>(0)?, r.get::<_, String>(1)?, r.get::<_, Vec<u8>>(2)?))
        })?;
        let mut ids = Vec::new();
        for row in rows {
            let (id, uuid, enc) = row?;
            let Ok(pt) = self.decrypt(format!("msg:{uuid}").as_bytes(), &enc) else {
                continue;
            };
            let Ok(v) = serde_json::from_slice::<serde_json::Value>(&pt) else {
                continue;
            };
            let text = v.get("text").and_then(|t| t.as_str()).unwrap_or_default();
            if text.to_lowercase().contains(&needle) {
                ids.push(id);
                if ids.len() >= limit {
                    break;
                }
            }
        }
        Ok(ids)
    }

    pub fn messages_by_local_ids(&self, ids: &[i64]) -> anyhow::Result<Vec<StoredMessage>> {
        let mut out = Vec::new();
        for id in ids {
            let uuid: Option<String> = {
                let conn = self.conn.lock().unwrap();
                conn.query_row(
                    "SELECT msg_uuid FROM messages WHERE local_id = ?1",
                    params![id],
                    |r| r.get(0),
                )
                .optional()?
            };
            if let Some(u) = uuid {
                if let Some(m) = self.get_message(&u)? {
                    out.push(m);
                }
            }
        }
        Ok(out)
    }
}

fn map_conversation_row(r: &rusqlite::Row<'_>) -> rusqlite::Result<ConversationRecord> {
    let members_json: String = r.get(11)?;
    Ok(ConversationRecord {
        conv_id: r.get(0)?,
        conv_type: r.get(1)?,
        peer_id: r.get(2)?,
        title: r.get(3)?,
        last_msg_preview: r.get(4)?,
        last_msg_at_ms: r.get(5)?,
        unread_count: r.get::<_, i64>(6)? as u32,
        at_me_count: r.get::<_, i64>(7)? as u32,
        draft_text: r.get(8)?,
        is_pinned: r.get::<_, i32>(9)? != 0,
        is_muted: r.get::<_, i32>(10)? != 0,
        member_ids: serde_json::from_str(&members_json).unwrap_or_default(),
    })
}

fn read_conversation(conn: &Connection, conv_id: &str) -> rusqlite::Result<Option<ConversationRecord>> {
    conn.query_row(
        "SELECT conv_id, conv_type, peer_id, title, last_msg_preview, last_msg_at_ms,
                unread_count, at_me_count, draft_text, is_pinned, is_muted, member_ids_json
         FROM conversations WHERE conv_id = ?1",
        params![conv_id],
        map_conversation_row,
    )
    .optional()
}

impl LocalDb {
    // ---- full-migration backup snapshot export / import -----------------

    pub fn export_ratchet_sessions(&self) -> anyhow::Result<Vec<(String, DoubleRatchetSession)>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare("SELECT peer_id, enc_session FROM ratchet_sessions ORDER BY peer_id")?;
        let rows = stmt.query_map([], |r| Ok((r.get::<_, String>(0)?, r.get::<_, Vec<u8>>(1)?)))?;
        let mut out = Vec::new();
        for row in rows {
            let (peer_id, blob) = row?;
            let pt = self.decrypt(format!("ratchet:{peer_id}").as_bytes(), &blob)?;
            out.push((peer_id, serde_json::from_slice(&pt)?));
        }
        Ok(out)
    }

    pub fn export_my_sender_keys(&self) -> anyhow::Result<Vec<SenderKeyState>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare("SELECT group_id, enc_state FROM my_sender_keys ORDER BY group_id")?;
        let rows = stmt.query_map([], |r| Ok((r.get::<_, String>(0)?, r.get::<_, Vec<u8>>(1)?)))?;
        let mut out = Vec::new();
        for row in rows {
            let (gid, blob) = row?;
            let pt = self.decrypt(format!("mysk:{gid}").as_bytes(), &blob)?;
            out.push(serde_json::from_slice(&pt)?);
        }
        Ok(out)
    }

    pub fn export_peer_sender_keys(&self) -> anyhow::Result<Vec<SenderKeyRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT group_id, sender_id, enc_record FROM peer_sender_keys ORDER BY group_id, sender_id",
        )?;
        let rows = stmt.query_map([], |r| {
            Ok((
                r.get::<_, String>(0)?,
                r.get::<_, String>(1)?,
                r.get::<_, Vec<u8>>(2)?,
            ))
        })?;
        let mut out = Vec::new();
        for row in rows {
            let (gid, sid, blob) = row?;
            let pt = self.decrypt(format!("{gid}:{sid}").as_bytes(), &blob)?;
            out.push(serde_json::from_slice(&pt)?);
        }
        Ok(out)
    }

    pub fn export_profiles(&self) -> anyhow::Result<Vec<(String, String, String)>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare("SELECT user_id, nickname, avatar FROM profiles ORDER BY user_id")?;
        let rows = stmt.query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn export_group_prefs(&self) -> anyhow::Result<Vec<(String, GroupPrefs)>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT group_id, my_alias, muted, pinned FROM group_prefs ORDER BY group_id",
        )?;
        let rows = stmt.query_map([], |r| {
            Ok((
                r.get::<_, String>(0)?,
                GroupPrefs {
                    my_alias: r.get(1)?,
                    muted: r.get::<_, i32>(2)? != 0,
                    pinned: r.get::<_, i32>(3)? != 0,
                },
            ))
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn export_left_groups(&self) -> anyhow::Result<Vec<String>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare("SELECT key FROM settings WHERE key LIKE 'left_group:%'")?;
        let rows = stmt.query_map([], |r| r.get::<_, String>(0))?;
        let mut out = Vec::new();
        for row in rows {
            if let Some(gid) = row?.strip_prefix("left_group:") {
                out.push(gid.to_string());
            }
        }
        out.sort();
        Ok(out)
    }

    pub fn export_messages(&self) -> anyhow::Result<Vec<StoredMessage>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT local_id, msg_uuid, conv_id, sender_id, sender_name, msg_type, enc_content,
                    reply_to_msg_uuid, send_status, created_at_ms, is_revoked, attachment_id
             FROM messages ORDER BY local_id ASC",
        )?;
        let rows = stmt.query_map([], |r| {
            Ok((
                r.get::<_, i64>(0)?,
                r.get::<_, String>(1)?,
                r.get::<_, String>(2)?,
                r.get::<_, String>(3)?,
                r.get::<_, String>(4)?,
                r.get::<_, String>(5)?,
                r.get::<_, Vec<u8>>(6)?,
                r.get::<_, Option<String>>(7)?,
                r.get::<_, String>(8)?,
                r.get::<_, i64>(9)?,
                r.get::<_, i32>(10)? != 0,
                r.get::<_, Option<String>>(11)?,
            ))
        })?;
        let mut out = Vec::new();
        for row in rows {
            let (
                local_id,
                msg_uuid,
                conv_id,
                sender_id,
                sender_name,
                msg_type,
                enc,
                reply_to,
                status,
                created,
                revoked,
                attachment_id,
            ) = row?;
            let content =
                String::from_utf8(self.decrypt(format!("msg:{msg_uuid}").as_bytes(), &enc)?)?;
            out.push(StoredMessage {
                local_id,
                msg_uuid,
                conv_id,
                sender_id,
                sender_name,
                msg_type,
                content_json: content,
                reply_to_msg_uuid: reply_to,
                send_status: status,
                created_at_ms: created,
                is_revoked: revoked,
                attachment_id,
            });
        }
        Ok(out)
    }

    pub fn export_attachments(&self) -> anyhow::Result<Vec<AttachmentRecord>> {
        self.list_attachments(None)
    }

    /// Imports a logical snapshot into a freshly opened restored database.
    /// Every record is re-encrypted with this database's vault key.
    #[allow(clippy::too_many_arguments)]
    pub fn import_chat_snapshot(
        &self,
        contacts: &[ContactRecord],
        profiles: &[(String, String, String)],
        conversations: &[ConversationRecord],
        messages: &[StoredMessage],
        attachments: &[AttachmentRecord],
        group_prefs: &[(String, GroupPrefs)],
        left_groups: &[String],
    ) -> anyhow::Result<()> {
        {
            let mut conn = self.conn.lock().unwrap();
            let tx = conn.transaction()?;
            for c in contacts {
                tx.execute(
                    "INSERT OR REPLACE INTO contacts
                     (user_id, remark_name, nickname, ik_sign_pub, ik_dh_pub, safety_verified,
                      key_changed_unacked, blocked, avatar, profile_group)
                     VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)",
                    params![
                        c.user_id,
                        c.remark_name,
                        c.nickname,
                        c.ik_sign_pub,
                        c.ik_dh_pub,
                        i32::from(c.safety_verified),
                        i32::from(c.key_changed_unacked),
                        i32::from(c.blocked),
                        c.avatar,
                        c.profile_group
                    ],
                )?;
            }
            for (uid, nick, avatar) in profiles {
                tx.execute(
                    "INSERT OR REPLACE INTO profiles (user_id, nickname, avatar) VALUES (?1, ?2, ?3)",
                    params![uid, nick, avatar],
                )?;
            }
            for c in conversations {
                let members_json = serde_json::to_string(&c.member_ids)?;
                tx.execute(
                    "INSERT OR REPLACE INTO conversations
                     (conv_id, conv_type, peer_id, title, last_msg_preview, last_msg_at_ms,
                      unread_count, at_me_count, draft_text, is_pinned, is_muted, member_ids_json,
                      updated_at_ms)
                     VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13)",
                    params![
                        c.conv_id,
                        c.conv_type,
                        c.peer_id,
                        c.title,
                        c.last_msg_preview,
                        c.last_msg_at_ms,
                        c.unread_count as i64,
                        c.at_me_count as i64,
                        c.draft_text,
                        i32::from(c.is_pinned),
                        i32::from(c.is_muted),
                        members_json,
                        c.last_msg_at_ms
                    ],
                )?;
            }
            for m in messages {
                let enc = self.encrypt(
                    format!("msg:{}", m.msg_uuid).as_bytes(),
                    m.content_json.as_bytes(),
                )?;
                let local_id = if m.local_id > 0 {
                    tx.execute(
                        "INSERT OR REPLACE INTO messages
                         (local_id, msg_uuid, conv_id, sender_id, sender_name, msg_type,
                          enc_content, reply_to_msg_uuid, send_status, created_at_ms,
                          is_revoked, attachment_id)
                         VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)",
                        params![
                            m.local_id,
                            m.msg_uuid,
                            m.conv_id,
                            m.sender_id,
                            m.sender_name,
                            m.msg_type,
                            enc,
                            m.reply_to_msg_uuid,
                            m.send_status,
                            m.created_at_ms,
                            i32::from(m.is_revoked),
                            m.attachment_id
                        ],
                    )?;
                    m.local_id
                } else {
                    tx.execute(
                        "INSERT OR REPLACE INTO messages
                         (msg_uuid, conv_id, sender_id, sender_name, msg_type, enc_content,
                          reply_to_msg_uuid, send_status, created_at_ms, is_revoked, attachment_id)
                         VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)",
                        params![
                            m.msg_uuid,
                            m.conv_id,
                            m.sender_id,
                            m.sender_name,
                            m.msg_type,
                            enc,
                            m.reply_to_msg_uuid,
                            m.send_status,
                            m.created_at_ms,
                            i32::from(m.is_revoked),
                            m.attachment_id
                        ],
                    )?;
                    tx.last_insert_rowid()
                };
                let text_for_index =
                    serde_json::from_str::<serde_json::Value>(&m.content_json)
                        .ok()
                        .and_then(|v| v.get("text").and_then(|t| t.as_str()).map(String::from))
                        .unwrap_or_default();
                self.index_text_tx(&tx, local_id, &text_for_index)?;
            }
            for (gid, p) in group_prefs {
                tx.execute(
                    "INSERT OR REPLACE INTO group_prefs (group_id, my_alias, muted, pinned)
                     VALUES (?1, ?2, ?3, ?4)",
                    params![
                        gid,
                        p.my_alias,
                        i32::from(p.muted),
                        i32::from(p.pinned)
                    ],
                )?;
            }
            for gid in left_groups {
                tx.execute(
                    "INSERT OR REPLACE INTO settings (key, value) VALUES (?1, '1')",
                    params![format!("left_group:{gid}")],
                )?;
            }
            tx.commit()?;
        }
        for a in attachments {
            self.insert_attachment(a)?;
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crypto_e2ee::double_ratchet::DoubleRatchetSession;
    use crypto_e2ee::identity::IdentityKeyPair;

    fn test_db() -> (tempfile::TempDir, LocalDb) {
        let dir = tempfile::tempdir().unwrap();
        let db = LocalDb::open(&dir.path().join("test.db"), VaultKey::random()).unwrap();
        (dir, db)
    }

    #[test]
    fn message_content_is_encrypted_and_searchable() {
        let (_dir, db) = test_db();
        db.ensure_conversation("direct:bob", "direct", "bob", "Bob").unwrap();
        let msg = StoredMessage {
            msg_uuid: "u1".into(),
            conv_id: "direct:bob".into(),
            sender_id: "alice".into(),
            sender_name: "Alice".into(),
            msg_type: "Text".into(),
            content_json: r#"{"text":"项目进度报告：今天完成端到端加密模块"}"#.into(),
            send_status: "Sent".into(),
            created_at_ms: now_ms(),
            ..Default::default()
        };
        let id = db.insert_message(&msg, "项目进度报告", false, false).unwrap();
        assert!(id > 0);

        let raw = std::fs::read(_dir.path().join("test.db")).unwrap();
        assert!(!raw.windows("端到端".len()).any(|w| w == "端到端".as_bytes()));

        let hits = db.search_message_ids("端到端加密", 10).unwrap();
        assert_eq!(hits, vec![id]);
    }

    #[test]
    fn ratchet_and_message_commit_atomically() {
        let (_dir, db) = test_db();
        let alice = IdentityKeyPair::generate();
        let bob = IdentityKeyPair::generate();
        let bob_spk = SignedPreKey::generate(1, &bob);
        let opk = OneTimePreKey::generate(1);
        let bundle = crypto_e2ee::identity::PreKeyBundle {
            ik_sign_pub: bob.sign_public,
            ik_dh_pub: bob.dh_public,
            identity_binding_sig: bob.binding_signature.clone(),
            spk_id: bob_spk.spk_id,
            spk_pub: bob_spk.public,
            spk_sig: bob_spk.signature.clone(),
            opk: Some((opk.opk_id, opk.public)),
        };
        let init = crypto_e2ee::x3dh::x3dh_initiate(&alice, &bundle).unwrap();
        let session =
            DoubleRatchetSession::init_alice(init.root_key, bob_spk.public, init.associated_data)
                .unwrap();
        db.ensure_conversation("direct:bob", "direct", "bob", "Bob").unwrap();
        let msg = StoredMessage {
            msg_uuid: "m1".into(),
            conv_id: "direct:bob".into(),
            sender_id: "alice".into(),
            msg_type: "Text".into(),
            content_json: r#"{"text":"hi"}"#.into(),
            send_status: "Sent".into(),
            created_at_ms: now_ms(),
            ..Default::default()
        };
        db.commit_message_and_ratchet("bob", &session, &msg, "hi", false, false)
            .unwrap();
        assert!(db.load_ratchet_session("bob").unwrap().is_some());
        assert_eq!(db.list_messages("direct:bob", 0, 10).unwrap().0.len(), 1);
    }

    #[test]
    fn attachment_metadata_roundtrip() {
        let (_dir, db) = test_db();
        let a = AttachmentRecord {
            attachment_id: "a1".into(),
            msg_uuid: "m1".into(),
            conv_id: "direct:bob".into(),
            blob_id: "b1".into(),
            file_name: "机密文件.pdf".into(),
            file_size: 1024,
            mime_type: "application/pdf".into(),
            file_key: [7u8; 32],
            base_nonce: [9u8; 12],
            chunk_size: 1024,
            total_chunks: 1,
            transfer_state: "Pending".into(),
            is_mine: true,
            ..Default::default()
        };
        db.insert_attachment(&a).unwrap();
        let got = db.get_attachment("a1").unwrap().unwrap();
        assert_eq!(got.file_name, "机密文件.pdf");
        assert_eq!(got.file_key, [7u8; 32]);
        let raw = std::fs::read(_dir.path().join("test.db")).unwrap();
        assert!(!raw.windows("机密文件".len()).any(|w| w == "机密文件".as_bytes()));
    }
}
