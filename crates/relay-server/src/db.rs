use std::path::Path;
use std::sync::Mutex;
use std::time::{SystemTime, UNIX_EPOCH};

use rusqlite::{params, Connection, OptionalExtension};

pub struct RelayDb {
    conn: Mutex<Connection>,
}

#[derive(Clone, Debug)]
pub struct UserRecord {
    pub user_id: String,
    pub ik_sign_pub: Vec<u8>,
    pub ik_dh_pub: Vec<u8>,
    pub identity_binding_sig: Vec<u8>,
    pub spk_id: u32,
    pub spk_pub: Vec<u8>,
    pub spk_sig: Vec<u8>,
    pub display_name: String,
    pub avatar: String,
}

#[derive(Clone, Debug)]
pub struct OfflineEnvelopeRecord {
    pub id: i64,
    pub msg_uuid: String,
    pub target_type: i32,
    pub sender_id: String,
    pub target_id: String,
    pub group_epoch: u64,
    pub ciphertext_payload: Vec<u8>,
    pub sender_timestamp_ms: i64,
}

#[derive(Clone, Debug)]
pub struct BlobRecord {
    pub blob_id: String,
    pub uploader_id: String,
    pub total_size: u64,
    pub chunk_size: u32,
    pub chunk_count: u32,
    pub storage_path: String,
    pub completed: bool,
    pub expires_at: i64,
    pub created_at: i64,
    pub mime_type: String,
    /// On-disk ciphertext bytes (`total_size + chunk_count * 16` chunk tags).
    pub ciphertext_size: u64,
    /// Set before cleanup removes an expired/deleted blob; blocks new operations.
    pub deleting: bool,
}

/// A signed group-state update queued for a member that was removed while offline.
#[derive(Clone, Debug)]
pub struct GroupNoticeRecord {
    pub recipient_id: String,
    pub group_id: String,
    pub epoch: u64,
    pub signed_state_blob: Vec<u8>,
}

#[derive(Clone, Debug)]
pub struct BackupMetaRecord {
    pub user_id: String,
    pub current_version: i64,
    pub recovery_pub: Vec<u8>,
    pub kdf_algo: String,
    pub kdf_iterations: i64,
    pub salt: Vec<u8>,
    pub updated_at: i64,
    pub sha256: String,
    pub size: i64,
    pub storage_path: String,
    pub created_at: i64,
}

#[derive(Clone, Debug)]
pub struct BackupVersionRecord {
    pub user_id: String,
    pub version: i64,
    pub sha256: String,
    pub size: i64,
    pub storage_path: String,
    pub created_at: i64,
}

/// A pending group-dissolved notice for an offline member.
#[derive(Clone, Debug)]
pub struct GroupDissolveRecord {
    pub recipient_id: String,
    pub group_id: String,
    pub sender_id: String,
    pub dissolved_at_ms: i64,
    pub sender_signature: Vec<u8>,
}

fn now_secs() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0)
}

fn column_exists(conn: &Connection, table: &str, column: &str) -> anyhow::Result<bool> {
    let mut stmt = conn.prepare(&format!("PRAGMA table_info({table})"))?;
    let mut rows = stmt.query([])?;
    while let Some(row) = rows.next()? {
        let name: String = row.get(1)?;
        if name == column {
            return Ok(true);
        }
    }
    Ok(false)
}

impl RelayDb {
    pub fn open(db_path: &Path) -> anyhow::Result<Self> {
        if let Some(parent) = db_path.parent() {
            std::fs::create_dir_all(parent)?;
        }
        let conn = Connection::open(db_path)?;
        conn.execute_batch(
            "
            PRAGMA journal_mode = WAL;
            PRAGMA foreign_keys = ON;

            CREATE TABLE IF NOT EXISTS users (
                user_id TEXT PRIMARY KEY,
                ik_sign_pub BLOB NOT NULL,
                ik_dh_pub BLOB NOT NULL,
                identity_binding_sig BLOB NOT NULL,
                spk_id INTEGER NOT NULL,
                spk_pub BLOB NOT NULL,
                spk_sig BLOB NOT NULL,
                display_name TEXT NOT NULL DEFAULT '',
                avatar TEXT NOT NULL DEFAULT '',
                profile_group TEXT NOT NULL DEFAULT '',
                created_at INTEGER NOT NULL,
                last_seen_at INTEGER NOT NULL
            );

            CREATE TABLE IF NOT EXISTS one_time_prekeys (
                user_id TEXT NOT NULL,
                opk_id INTEGER NOT NULL,
                opk_pub BLOB NOT NULL,
                consumed INTEGER NOT NULL DEFAULT 0,
                PRIMARY KEY (user_id, opk_id)
            );

            CREATE TABLE IF NOT EXISTS groups (
                group_id TEXT PRIMARY KEY,
                current_epoch INTEGER NOT NULL,
                latest_signed_state_blob BLOB NOT NULL,
                updated_at INTEGER NOT NULL
            );

            CREATE TABLE IF NOT EXISTS group_routing_members (
                group_id TEXT NOT NULL,
                user_id TEXT NOT NULL,
                role INTEGER NOT NULL,
                PRIMARY KEY (group_id, user_id)
            );

            CREATE TABLE IF NOT EXISTS group_state_history (
                group_id TEXT NOT NULL,
                epoch INTEGER NOT NULL,
                signed_state_blob BLOB NOT NULL,
                PRIMARY KEY (group_id, epoch)
            );

            CREATE TABLE IF NOT EXISTS offline_envelopes (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                recipient_id TEXT NOT NULL,
                msg_uuid TEXT NOT NULL,
                target_type INTEGER NOT NULL,
                sender_id TEXT NOT NULL,
                target_id TEXT NOT NULL,
                group_epoch INTEGER NOT NULL,
                ciphertext_payload BLOB NOT NULL,
                sender_timestamp_ms INTEGER NOT NULL,
                created_at INTEGER NOT NULL,
                UNIQUE(recipient_id, msg_uuid)
            );

            CREATE TABLE IF NOT EXISTS blob_objects (
                blob_id TEXT PRIMARY KEY,
                uploader_id TEXT NOT NULL,
                total_size INTEGER NOT NULL,
                chunk_size INTEGER NOT NULL,
                chunk_count INTEGER NOT NULL,
                storage_path TEXT NOT NULL,
                completed INTEGER NOT NULL DEFAULT 0,
                expires_at INTEGER NOT NULL,
                created_at INTEGER NOT NULL DEFAULT 0,
                mime_type TEXT NOT NULL DEFAULT '',
                ciphertext_size INTEGER NOT NULL DEFAULT 0,
                deleting INTEGER NOT NULL DEFAULT 0
            );

            CREATE TABLE IF NOT EXISTS contact_group_state (
                id INTEGER PRIMARY KEY CHECK (id = 1),
                snapshot BLOB NOT NULL,
                updated_by TEXT NOT NULL,
                updated_at INTEGER NOT NULL
            );

            CREATE TABLE IF NOT EXISTS group_notice_queue (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                recipient_id TEXT NOT NULL,
                group_id TEXT NOT NULL,
                epoch INTEGER NOT NULL,
                signed_state_blob BLOB NOT NULL,
                created_at INTEGER NOT NULL,
                UNIQUE(recipient_id, group_id, epoch)
            );

            CREATE TABLE IF NOT EXISTS group_dissolve_queue (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                recipient_id TEXT NOT NULL,
                group_id TEXT NOT NULL,
                sender_id TEXT NOT NULL,
                dissolved_at_ms INTEGER NOT NULL,
                sender_signature BLOB NOT NULL,
                created_at INTEGER NOT NULL,
                UNIQUE(recipient_id, group_id)
            );

            CREATE TABLE IF NOT EXISTS user_backups (
                user_id TEXT PRIMARY KEY,
                current_version INTEGER NOT NULL,
                recovery_pub BLOB NOT NULL,
                kdf_algo TEXT NOT NULL,
                kdf_iterations INTEGER NOT NULL,
                salt BLOB NOT NULL,
                updated_at INTEGER NOT NULL
            );

            CREATE TABLE IF NOT EXISTS user_backup_versions (
                user_id TEXT NOT NULL,
                version INTEGER NOT NULL,
                sha256 TEXT NOT NULL,
                size INTEGER NOT NULL,
                storage_path TEXT NOT NULL,
                created_at INTEGER NOT NULL,
                PRIMARY KEY (user_id, version)
            );
            ",
        )?;
        let _ = conn.execute(
            "ALTER TABLE users ADD COLUMN avatar TEXT NOT NULL DEFAULT ''",
            [],
        );
        let _ = conn.execute(
            "ALTER TABLE users ADD COLUMN profile_group TEXT NOT NULL DEFAULT ''",
            [],
        );
        // Incremental schema upgrade for relay databases created by older builds.
        for (column, ddl) in [
            ("created_at", "created_at INTEGER NOT NULL DEFAULT 0"),
            ("mime_type", "mime_type TEXT NOT NULL DEFAULT ''"),
            ("ciphertext_size", "ciphertext_size INTEGER NOT NULL DEFAULT 0"),
            ("deleting", "deleting INTEGER NOT NULL DEFAULT 0"),
        ] {
            if !column_exists(&conn, "blob_objects", column)? {
                conn.execute_batch(&format!(
                    "ALTER TABLE blob_objects ADD COLUMN {ddl}"
                ))?;
            }
        }
        // Best-effort backfill for rows created before created_at/ciphertext_size existed.
        // Historical relay TTL was fixed at 168 hours (7 days).
        let _ = conn.execute(
            "UPDATE blob_objects SET created_at = CASE
                 WHEN expires_at > 604800 THEN expires_at - 604800 ELSE 0 END
             WHERE created_at = 0",
            [],
        );
        let _ = conn.execute(
            "UPDATE blob_objects SET ciphertext_size = total_size + chunk_count * 16
             WHERE ciphertext_size = 0 AND total_size > 0",
            [],
        );
        Ok(Self {
            conn: Mutex::new(conn),
        })
    }

    pub fn upsert_user(
        &self,
        user_id: &str,
        ik_sign_pub: &[u8],
        ik_dh_pub: &[u8],
        identity_binding_sig: &[u8],
        spk_id: u32,
        spk_pub: &[u8],
        spk_sig: &[u8],
        display_name: &str,
        avatar: &str,
        opks: &[(u32, Vec<u8>)],
    ) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        let ts = now_secs();

        // Check existing identity key: prevent silent account hijacking
        let existing: Option<Vec<u8>> = tx
            .query_row(
                "SELECT ik_sign_pub FROM users WHERE user_id = ?1",
                params![user_id],
                |r| r.get(0),
            )
            .optional()?;
        if let Some(ex_pub) = existing {
            if ex_pub != ik_sign_pub {
                anyhow::bail!("user_id already registered with a different identity key");
            }
        }

        tx.execute(
            "INSERT INTO users (user_id, ik_sign_pub, ik_dh_pub, identity_binding_sig, spk_id, spk_pub, spk_sig, display_name, avatar, created_at, last_seen_at)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?10)
             ON CONFLICT(user_id) DO UPDATE SET
               spk_id = excluded.spk_id,
               spk_pub = excluded.spk_pub,
               spk_sig = excluded.spk_sig,
               display_name = CASE WHEN excluded.display_name != '' THEN excluded.display_name ELSE users.display_name END,
               avatar = CASE WHEN excluded.avatar != '' THEN excluded.avatar ELSE users.avatar END,
               last_seen_at = excluded.last_seen_at",
            params![user_id, ik_sign_pub, ik_dh_pub, identity_binding_sig, spk_id, spk_pub, spk_sig, display_name, avatar, ts],
        )?;

        for (opk_id, opk_pub) in opks {
            tx.execute(
                "INSERT OR IGNORE INTO one_time_prekeys (user_id, opk_id, opk_pub, consumed) VALUES (?1, ?2, ?3, 0)",
                params![user_id, opk_id, opk_pub],
            )?;
        }
        tx.commit()?;
        Ok(())
    }

    pub fn update_user_profile(
        &self,
        user_id: &str,
        display_name: &str,
        avatar: &str,
        profile_group: &str,
    ) -> anyhow::Result<bool> {
        let conn = self.conn.lock().unwrap();
        let n = conn.execute(
            "UPDATE users SET display_name = ?2, avatar = ?3, profile_group = ?4, last_seen_at = ?5 WHERE user_id = ?1",
            params![user_id, display_name, avatar, profile_group, now_secs()],
        )?;
        Ok(n > 0)
    }

    pub fn get_user(&self, user_id: &str) -> anyhow::Result<Option<UserRecord>> {
        let conn = self.conn.lock().unwrap();
        let rec = conn
            .query_row(
                "SELECT user_id, ik_sign_pub, ik_dh_pub, identity_binding_sig, spk_id, spk_pub, spk_sig, display_name, avatar
                 FROM users WHERE user_id = ?1",
                params![user_id],
                |r| {
                    Ok(UserRecord {
                        user_id: r.get(0)?,
                        ik_sign_pub: r.get(1)?,
                        ik_dh_pub: r.get(2)?,
                        identity_binding_sig: r.get(3)?,
                        spk_id: r.get(4)?,
                        spk_pub: r.get(5)?,
                        spk_sig: r.get(6)?,
                        display_name: r.get(7)?,
                        avatar: r.get(8)?,
                    })
                },
            )
            .optional()?;
        Ok(rec)
    }

    pub fn list_directory(&self) -> anyhow::Result<Vec<(String, String, String, Vec<u8>, String)>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT user_id, display_name, avatar, ik_sign_pub, profile_group FROM users ORDER BY user_id",
        )?;
        let rows = stmt.query_map([], |r| {
            Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?))
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn consume_one_opk(&self, user_id: &str) -> anyhow::Result<Option<(u32, Vec<u8>)>> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        let opk: Option<(u32, Vec<u8>)> = tx
            .query_row(
                "SELECT opk_id, opk_pub FROM one_time_prekeys WHERE user_id = ?1 AND consumed = 0 ORDER BY opk_id LIMIT 1",
                params![user_id],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .optional()?;
        if let Some((opk_id, _)) = opk {
            tx.execute(
                "UPDATE one_time_prekeys SET consumed = 1 WHERE user_id = ?1 AND opk_id = ?2",
                params![user_id, opk_id],
            )?;
        }
        tx.commit()?;
        Ok(opk)
    }

    pub fn store_offline_envelope(
        &self,
        recipient_id: &str,
        msg_uuid: &str,
        target_type: i32,
        sender_id: &str,
        target_id: &str,
        group_epoch: u64,
        ciphertext_payload: &[u8],
        sender_timestamp_ms: i64,
    ) -> anyhow::Result<i64> {
        let conn = self.conn.lock().unwrap();
        let ts = now_secs();
        conn.execute(
            "INSERT OR IGNORE INTO offline_envelopes
             (recipient_id, msg_uuid, target_type, sender_id, target_id, group_epoch, ciphertext_payload, sender_timestamp_ms, created_at)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9)",
            params![
                recipient_id,
                msg_uuid,
                target_type,
                sender_id,
                target_id,
                group_epoch as i64,
                ciphertext_payload,
                sender_timestamp_ms,
                ts
            ],
        )?;
        Ok(conn.last_insert_rowid())
    }

    pub fn fetch_offline_envelopes(&self, recipient_id: &str) -> anyhow::Result<Vec<OfflineEnvelopeRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT id, msg_uuid, target_type, sender_id, target_id, group_epoch, ciphertext_payload, sender_timestamp_ms
             FROM offline_envelopes WHERE recipient_id = ?1 ORDER BY id ASC",
        )?;
        let rows = stmt.query_map(params![recipient_id], |r| {
            Ok(OfflineEnvelopeRecord {
                id: r.get(0)?,
                msg_uuid: r.get(1)?,
                target_type: r.get(2)?,
                sender_id: r.get(3)?,
                target_id: r.get(4)?,
                group_epoch: r.get::<_, i64>(5)? as u64,
                ciphertext_payload: r.get(6)?,
                sender_timestamp_ms: r.get(7)?,
            })
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn ack_offline_envelopes(&self, recipient_id: &str, msg_uuids: &[String]) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        for id in msg_uuids {
            tx.execute(
                "DELETE FROM offline_envelopes WHERE recipient_id = ?1 AND msg_uuid = ?2",
                params![recipient_id, id],
            )?;
        }
        tx.commit()?;
        Ok(())
    }

    pub fn save_group_state(
        &self,
        group_id: &str,
        epoch: u64,
        latest_blob: &[u8],
        members: &[(String, i32)],
    ) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        let ts = now_secs();
        tx.execute(
            "INSERT INTO groups (group_id, current_epoch, latest_signed_state_blob, updated_at)
             VALUES (?1, ?2, ?3, ?4)
             ON CONFLICT(group_id) DO UPDATE SET
               current_epoch = excluded.current_epoch,
               latest_signed_state_blob = excluded.latest_signed_state_blob,
               updated_at = excluded.updated_at",
            params![group_id, epoch as i64, latest_blob, ts],
        )?;
        tx.execute(
            "INSERT OR REPLACE INTO group_state_history (group_id, epoch, signed_state_blob)
             VALUES (?1, ?2, ?3)",
            params![group_id, epoch as i64, latest_blob],
        )?;
        tx.execute(
            "DELETE FROM group_routing_members WHERE group_id = ?1",
            params![group_id],
        )?;
        for (uid, role) in members {
            tx.execute(
                "INSERT INTO group_routing_members (group_id, user_id, role) VALUES (?1, ?2, ?3)",
                params![group_id, uid, role],
            )?;
        }
        tx.commit()?;
        Ok(())
    }

    pub fn get_group_state_blob(&self, group_id: &str) -> anyhow::Result<Option<Vec<u8>>> {
        let conn = self.conn.lock().unwrap();
        let res = conn
            .query_row(
                "SELECT latest_signed_state_blob FROM groups WHERE group_id = ?1",
                params![group_id],
                |r| r.get(0),
            )
            .optional()?;
        Ok(res)
    }

    /// Complete signed-state chain (epoch 1..N) so late joiners / offline members
    /// can verify every transition instead of trusting a server snapshot.
    pub fn get_group_state_chain(&self, group_id: &str) -> anyhow::Result<Vec<Vec<u8>>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT signed_state_blob FROM group_state_history WHERE group_id = ?1 ORDER BY epoch ASC",
        )?;
        let rows = stmt.query_map(params![group_id], |r| r.get(0))?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn get_group_members(&self, group_id: &str) -> anyhow::Result<Vec<String>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare("SELECT user_id FROM group_routing_members WHERE group_id = ?1")?;
        let rows = stmt.query_map(params![group_id], |r| r.get(0))?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn create_blob(&self, rec: &BlobRecord) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "INSERT INTO blob_objects
                (blob_id, uploader_id, total_size, chunk_size, chunk_count, storage_path,
                 completed, expires_at, created_at, mime_type, ciphertext_size, deleting)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)",
            params![
                rec.blob_id,
                rec.uploader_id,
                rec.total_size as i64,
                rec.chunk_size as i64,
                rec.chunk_count as i64,
                rec.storage_path,
                i32::from(rec.completed),
                rec.expires_at,
                rec.created_at,
                rec.mime_type,
                rec.ciphertext_size as i64,
                i32::from(rec.deleting)
            ],
        )?;
        Ok(())
    }

    pub fn mark_blob_deleting(&self, blob_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE blob_objects SET deleting = 1 WHERE blob_id = ?1",
            params![blob_id],
        )?;
        Ok(())
    }

    /// Returns `(global_used_ciphertext_bytes, uploader_used_ciphertext_bytes)`.
    pub fn blob_storage_used(&self, uploader_id: &str) -> anyhow::Result<(u64, u64)> {
        let conn = self.conn.lock().unwrap();
        let (total, user): (i64, i64) = conn.query_row(
            "SELECT COALESCE(SUM(ciphertext_size), 0),
                    COALESCE(SUM(CASE WHEN uploader_id = ?1 THEN ciphertext_size ELSE 0 END), 0)
             FROM blob_objects",
            params![uploader_id],
            |r| Ok((r.get(0)?, r.get(1)?)),
        )?;
        Ok((total.max(0) as u64, user.max(0) as u64))
    }

    pub fn mark_blob_completed(&self, blob_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE blob_objects SET completed = 1 WHERE blob_id = ?1",
            params![blob_id],
        )?;
        Ok(())
    }

    pub fn get_blob(&self, blob_id: &str) -> anyhow::Result<Option<BlobRecord>> {
        let conn = self.conn.lock().unwrap();
        let res = conn
            .query_row(
                "SELECT blob_id, uploader_id, total_size, chunk_size, chunk_count, storage_path,
                        completed, expires_at, created_at, mime_type, ciphertext_size, deleting
                 FROM blob_objects WHERE blob_id = ?1",
                params![blob_id],
                |r| {
                    Ok(BlobRecord {
                        blob_id: r.get(0)?,
                        uploader_id: r.get(1)?,
                        total_size: r.get::<_, i64>(2)? as u64,
                        chunk_size: r.get::<_, i64>(3)? as u32,
                        chunk_count: r.get::<_, i64>(4)? as u32,
                        storage_path: r.get(5)?,
                        completed: r.get::<_, i32>(6)? != 0,
                        expires_at: r.get(7)?,
                        created_at: r.get(8)?,
                        mime_type: r.get(9)?,
                        ciphertext_size: r.get::<_, i64>(10)?.max(0) as u64,
                        deleting: r.get::<_, i32>(11)? != 0,
                    })
                },
            )
            .optional()?;
        Ok(res)
    }

    pub fn touch_user_seen(&self, user_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "UPDATE users SET last_seen_at = ?2 WHERE user_id = ?1",
            params![user_id, now_secs()],
        )?;
        Ok(())
    }

    pub fn list_groups_for_user(&self, user_id: &str) -> anyhow::Result<Vec<String>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT group_id FROM group_routing_members WHERE user_id = ?1 ORDER BY group_id",
        )?;
        let rows = stmt.query_map(params![user_id], |r| r.get(0))?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn is_group_member(&self, group_id: &str, user_id: &str) -> anyhow::Result<bool> {
        let conn = self.conn.lock().unwrap();
        let hit: Option<i64> = conn
            .query_row(
                "SELECT 1 FROM group_routing_members WHERE group_id = ?1 AND user_id = ?2",
                params![group_id, user_id],
                |r| r.get(0),
            )
            .optional()?;
        Ok(hit.is_some())
    }

    pub fn group_member_role(&self, group_id: &str, user_id: &str) -> anyhow::Result<Option<i32>> {
        let conn = self.conn.lock().unwrap();
        let role: Option<i32> = conn
            .query_row(
                "SELECT role FROM group_routing_members WHERE group_id = ?1 AND user_id = ?2",
                params![group_id, user_id],
                |r| r.get(0),
            )
            .optional()?;
        Ok(role)
    }

    /// Deletes every relay-side record of a dissolved group: signed state,
    /// history, routing members and pending state notices.
    pub fn dissolve_group(&self, group_id: &str) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        tx.execute("DELETE FROM groups WHERE group_id = ?1", params![group_id])?;
        tx.execute(
            "DELETE FROM group_state_history WHERE group_id = ?1",
            params![group_id],
        )?;
        tx.execute(
            "DELETE FROM group_routing_members WHERE group_id = ?1",
            params![group_id],
        )?;
        tx.execute(
            "DELETE FROM group_notice_queue WHERE group_id = ?1",
            params![group_id],
        )?;
        tx.commit()?;
        Ok(())
    }

    pub fn count_offline_envelopes(&self, recipient_id: &str) -> anyhow::Result<u64> {
        let conn = self.conn.lock().unwrap();
        let n: i64 = conn.query_row(
            "SELECT COUNT(*) FROM offline_envelopes WHERE recipient_id = ?1",
            params![recipient_id],
            |r| r.get(0),
        )?;
        Ok(n as u64)
    }

    /// Drops the oldest overflow envelopes once a user's offline queue exceeds `max`.
    pub fn trim_offline_envelopes(&self, recipient_id: &str, max: u64) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        tx.execute(
            "DELETE FROM offline_envelopes WHERE recipient_id = ?1 AND id NOT IN (
                SELECT id FROM offline_envelopes WHERE recipient_id = ?1 ORDER BY id DESC LIMIT ?2
             )",
            params![recipient_id, max as i64],
        )?;
        tx.commit()?;
        Ok(())
    }

    pub fn prune_offline_envelopes(&self, older_than_secs: i64) -> anyhow::Result<usize> {
        let conn = self.conn.lock().unwrap();
        let cutoff = now_secs() - older_than_secs;
        let n = conn.execute(
            "DELETE FROM offline_envelopes WHERE created_at < ?1",
            params![cutoff],
        )?;
        Ok(n)
    }

    /// Expired blobs plus blobs marked `deleting` whose last active transfer
    /// has finished; cleanup is idempotent and retries these rows until purged.
    pub fn list_expired_blobs(&self, now: i64) -> anyhow::Result<Vec<BlobRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT blob_id, uploader_id, total_size, chunk_size, chunk_count, storage_path,
                    completed, expires_at, created_at, mime_type, ciphertext_size, deleting
             FROM blob_objects WHERE expires_at <= ?1 OR deleting = 1",
        )?;
        let rows = stmt.query_map(params![now], |r| {
            Ok(BlobRecord {
                blob_id: r.get(0)?,
                uploader_id: r.get(1)?,
                total_size: r.get::<_, i64>(2)? as u64,
                chunk_size: r.get::<_, i64>(3)? as u32,
                chunk_count: r.get::<_, i64>(4)? as u32,
                storage_path: r.get(5)?,
                completed: r.get::<_, i32>(6)? != 0,
                expires_at: r.get(7)?,
                created_at: r.get(8)?,
                mime_type: r.get(9)?,
                ciphertext_size: r.get::<_, i64>(10)?.max(0) as u64,
                deleting: r.get::<_, i32>(11)? != 0,
            })
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn delete_blob(&self, blob_id: &str) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute("DELETE FROM blob_objects WHERE blob_id = ?1", params![blob_id])?;
        Ok(())
    }

    // ---- pending group notices (removed members) --------------------------

    pub fn queue_group_notice(
        &self,
        recipient_id: &str,
        group_id: &str,
        epoch: u64,
        signed_state_blob: &[u8],
    ) -> anyhow::Result<()> {
        self.conn.lock().unwrap().execute(
            "INSERT INTO group_notice_queue
                (recipient_id, group_id, epoch, signed_state_blob, created_at)
             VALUES (?1, ?2, ?3, ?4, ?5)
             ON CONFLICT(recipient_id, group_id, epoch) DO UPDATE SET
                 signed_state_blob = excluded.signed_state_blob",
            params![
                recipient_id,
                group_id,
                epoch as i64,
                signed_state_blob,
                now_secs()
            ],
        )?;
        Ok(())
    }

    pub fn fetch_group_notices(&self, recipient_id: &str) -> anyhow::Result<Vec<GroupNoticeRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT recipient_id, group_id, epoch, signed_state_blob
             FROM group_notice_queue WHERE recipient_id = ?1 ORDER BY id ASC",
        )?;
        let rows = stmt.query_map(params![recipient_id], |r| {
            Ok(GroupNoticeRecord {
                recipient_id: r.get(0)?,
                group_id: r.get(1)?,
                epoch: r.get::<_, i64>(2)? as u64,
                signed_state_blob: r.get(3)?,
            })
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn delete_group_notice(
        &self,
        recipient_id: &str,
        group_id: &str,
        epoch: u64,
    ) -> anyhow::Result<()> {
        self.conn.lock().unwrap().execute(
            "DELETE FROM group_notice_queue WHERE recipient_id = ?1 AND group_id = ?2 AND epoch = ?3",
            params![recipient_id, group_id, epoch as i64],
        )?;
        Ok(())
    }

    pub fn prune_group_notices(&self, older_than_secs: i64) -> anyhow::Result<usize> {
        let cutoff = now_secs() - older_than_secs;
        Ok(self.conn.lock().unwrap().execute(
            "DELETE FROM group_notice_queue WHERE created_at < ?1",
            params![cutoff],
        )?)
    }

    // ---- pending group dissolved notices ---------------------------------

    #[allow(clippy::too_many_arguments)]
    pub fn queue_group_dissolve(
        &self,
        recipient_id: &str,
        group_id: &str,
        sender_id: &str,
        dissolved_at_ms: i64,
        sender_signature: &[u8],
    ) -> anyhow::Result<()> {
        self.conn.lock().unwrap().execute(
            "INSERT INTO group_dissolve_queue
                (recipient_id, group_id, sender_id, dissolved_at_ms, sender_signature, created_at)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6)
             ON CONFLICT(recipient_id, group_id) DO UPDATE SET
                 sender_id = excluded.sender_id,
                 dissolved_at_ms = excluded.dissolved_at_ms,
                 sender_signature = excluded.sender_signature",
            params![
                recipient_id,
                group_id,
                sender_id,
                dissolved_at_ms,
                sender_signature,
                now_secs()
            ],
        )?;
        Ok(())
    }

    pub fn fetch_group_dissolves(
        &self,
        recipient_id: &str,
    ) -> anyhow::Result<Vec<GroupDissolveRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT recipient_id, group_id, sender_id, dissolved_at_ms, sender_signature
             FROM group_dissolve_queue WHERE recipient_id = ?1 ORDER BY id ASC",
        )?;
        let rows = stmt.query_map(params![recipient_id], |r| {
            Ok(GroupDissolveRecord {
                recipient_id: r.get(0)?,
                group_id: r.get(1)?,
                sender_id: r.get(2)?,
                dissolved_at_ms: r.get(3)?,
                sender_signature: r.get(4)?,
            })
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn delete_group_dissolve(&self, recipient_id: &str, group_id: &str) -> anyhow::Result<()> {
        self.conn.lock().unwrap().execute(
            "DELETE FROM group_dissolve_queue WHERE recipient_id = ?1 AND group_id = ?2",
            params![recipient_id, group_id],
        )?;
        Ok(())
    }

    pub fn prune_group_dissolves(&self, older_than_secs: i64) -> anyhow::Result<usize> {
        let cutoff = now_secs() - older_than_secs;
        Ok(self.conn.lock().unwrap().execute(
            "DELETE FROM group_dissolve_queue WHERE created_at < ?1",
            params![cutoff],
        )?)
    }

    pub fn save_contact_groups(
        &self,
        snapshot: &[u8],
        updated_by: &str,
        updated_at: i64,
    ) -> anyhow::Result<()> {
        self.conn.lock().unwrap().execute(
            "INSERT INTO contact_group_state (id, snapshot, updated_by, updated_at)
             VALUES (1, ?1, ?2, ?3)
             ON CONFLICT(id) DO UPDATE SET snapshot = excluded.snapshot,
                 updated_by = excluded.updated_by, updated_at = excluded.updated_at",
            params![snapshot, updated_by, updated_at],
        )?;
        Ok(())
    }

    pub fn load_contact_groups(&self) -> anyhow::Result<Option<Vec<u8>>> {
        Ok(self
            .conn
            .lock()
            .unwrap()
            .query_row(
                "SELECT snapshot FROM contact_group_state WHERE id = 1",
                [],
                |r| r.get(0),
            )
            .optional()?)
    }

    // ---- encrypted migration backups -------------------------------------

    pub fn get_backup_meta(&self, user_id: &str) -> anyhow::Result<Option<BackupMetaRecord>> {
        let conn = self.conn.lock().unwrap();
        let rec = conn
            .query_row(
                "SELECT u.user_id, u.current_version, u.recovery_pub, u.kdf_algo, u.kdf_iterations,
                        u.salt, u.updated_at, v.sha256, v.size, v.storage_path, v.created_at
                 FROM user_backups u
                 JOIN user_backup_versions v
                   ON v.user_id = u.user_id AND v.version = u.current_version
                 WHERE u.user_id = ?1",
                params![user_id],
                |r| {
                    Ok(BackupMetaRecord {
                        user_id: r.get(0)?,
                        current_version: r.get(1)?,
                        recovery_pub: r.get(2)?,
                        kdf_algo: r.get(3)?,
                        kdf_iterations: r.get(4)?,
                        salt: r.get(5)?,
                        updated_at: r.get(6)?,
                        sha256: r.get(7)?,
                        size: r.get(8)?,
                        storage_path: r.get(9)?,
                        created_at: r.get(10)?,
                    })
                },
            )
            .optional()?;
        Ok(rec)
    }

    #[allow(clippy::too_many_arguments)]
    pub fn save_backup_version(
        &self,
        user_id: &str,
        version: i64,
        sha256: &str,
        size: i64,
        storage_path: &str,
        recovery_pub: &[u8],
        kdf_algo: &str,
        kdf_iterations: i64,
        salt: &[u8],
        updated_at: i64,
    ) -> anyhow::Result<()> {
        let mut conn = self.conn.lock().unwrap();
        let tx = conn.transaction()?;
        tx.execute(
            "INSERT INTO user_backups
                (user_id, current_version, recovery_pub, kdf_algo, kdf_iterations, salt, updated_at)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)
             ON CONFLICT(user_id) DO UPDATE SET
                current_version = excluded.current_version,
                recovery_pub = excluded.recovery_pub,
                kdf_algo = excluded.kdf_algo,
                kdf_iterations = excluded.kdf_iterations,
                salt = excluded.salt,
                updated_at = excluded.updated_at",
            params![
                user_id,
                version,
                recovery_pub,
                kdf_algo,
                kdf_iterations,
                salt,
                updated_at
            ],
        )?;
        tx.execute(
            "INSERT INTO user_backup_versions (user_id, version, sha256, size, storage_path, created_at)
             VALUES (?1, ?2, ?3, ?4, ?5, ?6)",
            params![user_id, version, sha256, size, storage_path, updated_at],
        )?;
        tx.commit()?;
        Ok(())
    }

    pub fn get_backup_version(
        &self,
        user_id: &str,
        version: i64,
    ) -> anyhow::Result<Option<BackupVersionRecord>> {
        let conn = self.conn.lock().unwrap();
        let rec = conn
            .query_row(
                "SELECT user_id, version, sha256, size, storage_path, created_at
                 FROM user_backup_versions WHERE user_id = ?1 AND version = ?2",
                params![user_id, version],
                |r| {
                    Ok(BackupVersionRecord {
                        user_id: r.get(0)?,
                        version: r.get(1)?,
                        sha256: r.get(2)?,
                        size: r.get(3)?,
                        storage_path: r.get(4)?,
                        created_at: r.get(5)?,
                    })
                },
            )
            .optional()?;
        Ok(rec)
    }

    pub fn list_backup_versions(&self, user_id: &str) -> anyhow::Result<Vec<BackupVersionRecord>> {
        let conn = self.conn.lock().unwrap();
        let mut stmt = conn.prepare(
            "SELECT user_id, version, sha256, size, storage_path, created_at
             FROM user_backup_versions WHERE user_id = ?1 ORDER BY version DESC",
        )?;
        let rows = stmt.query_map(params![user_id], |r| {
            Ok(BackupVersionRecord {
                user_id: r.get(0)?,
                version: r.get(1)?,
                sha256: r.get(2)?,
                size: r.get(3)?,
                storage_path: r.get(4)?,
                created_at: r.get(5)?,
            })
        })?;
        let mut out = Vec::new();
        for row in rows {
            out.push(row?);
        }
        Ok(out)
    }

    pub fn delete_backup_version(&self, user_id: &str, version: i64) -> anyhow::Result<()> {
        let conn = self.conn.lock().unwrap();
        conn.execute(
            "DELETE FROM user_backup_versions WHERE user_id = ?1 AND version = ?2",
            params![user_id, version],
        )?;
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::config::DirectoryMode;

    fn test_db() -> (tempfile::TempDir, RelayDb) {
        let dir = tempfile::tempdir().unwrap();
        let db = RelayDb::open(&dir.path().join("test.db")).unwrap();
        (dir, db)
    }

    #[test]
    fn offline_queue_trim_keeps_newest() {
        let (_dir, db) = test_db();
        for i in 0..5 {
            db.store_offline_envelope(
                "alice",
                &format!("m{i}"),
                1,
                "bob",
                "alice",
                0,
                b"ct",
                i,
            )
            .unwrap();
        }
        db.trim_offline_envelopes("alice", 2).unwrap();
        let rows = db.fetch_offline_envelopes("alice").unwrap();
        assert_eq!(rows.len(), 2);
        assert_eq!(rows[0].msg_uuid, "m3");
        assert_eq!(rows[1].msg_uuid, "m4");
    }

    #[test]
    fn group_membership_tracks_signed_state() {
        let (_dir, db) = test_db();
        db.save_group_state(
            "g1",
            2,
            b"state",
            &[("alice".to_string(), 2), ("bob".to_string(), 0)],
        )
        .unwrap();
        assert!(db.is_group_member("g1", "alice").unwrap());
        assert!(!db.is_group_member("g1", "carol").unwrap());
        assert_eq!(db.list_groups_for_user("bob").unwrap(), vec!["g1".to_string()]);
    }

    #[test]
    fn directory_mode_defaults() {
        assert_eq!(DirectoryMode::parse("strict").unwrap(), DirectoryMode::Strict);
        assert!(DirectoryMode::parse("bogus").is_err());
    }

    #[test]
    fn group_dissolve_clears_group_state_and_membership() {
        let (_dir, db) = test_db();
        db.save_group_state(
            "g1",
            1,
            b"state",
            &[("alice".to_string(), 2), ("bob".to_string(), 0)],
        )
        .unwrap();
        assert_eq!(db.group_member_role("g1", "alice").unwrap(), Some(2));
        db.dissolve_group("g1").unwrap();
        assert!(!db.is_group_member("g1", "alice").unwrap());
        assert!(db.get_group_state_blob("g1").unwrap().is_none());
        assert!(db.list_groups_for_user("bob").unwrap().is_empty());
    }

    #[test]
    fn group_notice_and_dissolve_queues_dedupe() {
        let (_dir, db) = test_db();
        db.queue_group_notice("bob", "g1", 2, b"state2").unwrap();
        db.queue_group_notice("bob", "g1", 2, b"state2b").unwrap();
        let notices = db.fetch_group_notices("bob").unwrap();
        assert_eq!(notices.len(), 1);
        assert_eq!(notices[0].signed_state_blob, b"state2b");
        db.delete_group_notice("bob", "g1", 2).unwrap();
        assert!(db.fetch_group_notices("bob").unwrap().is_empty());

        db.queue_group_dissolve("bob", "g1", "alice", 123, &[9u8; 64])
            .unwrap();
        db.queue_group_dissolve("bob", "g1", "alice", 124, &[8u8; 64])
            .unwrap();
        let list = db.fetch_group_dissolves("bob").unwrap();
        assert_eq!(list.len(), 1);
        assert_eq!(list[0].dissolved_at_ms, 124);
        db.delete_group_dissolve("bob", "g1").unwrap();
        assert!(db.fetch_group_dissolves("bob").unwrap().is_empty());
    }
}
