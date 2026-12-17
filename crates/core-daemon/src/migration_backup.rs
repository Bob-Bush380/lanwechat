//! v2 full-migration encrypted backup package.
//!
//! Compatibility: v1 `.lanwx` files (identity key only, JSON with `v:1` and a
//! `WXK1` blob) remain readable through the legacy import path. New full
//! backups use `format = "lanwechat-migration-backup"`, `v = 2` and include
//! the account's key material needed to decrypt historical ciphertext plus an
//! encrypted logical snapshot of the local chat database.

use anyhow::{bail, Context};
use crypto_e2ee::backup::{
    open_backup, recovery_public_from_password, seal_backup, BackupCryptoError,
    SALT_LEN as BACKUP_SALT_LEN, TAG_LEN as BACKUP_TAG_LEN,
};
use crypto_e2ee::double_ratchet::DoubleRatchetSession;
use crypto_e2ee::identity::{
    verify_identity_binding, IdentityKeyPair, OneTimePreKey, SignedPreKey,
};
use crypto_e2ee::sender_keys::{GroupState, SenderKeyRecord, SenderKeyState};
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use zeroize::Zeroize;

use crate::local_db::{
    AttachmentRecord, ContactRecord, ConversationRecord, GroupPrefs, StoredMessage,
};

pub const MIGRATION_FORMAT: &str = "lanwechat-migration-backup";
pub const MIGRATION_KIND: &str = "full-migration";
pub const MIGRATION_VERSION: u32 = 2;
pub const BACKUP_CIPHER_NAME: &str = "ChaCha20-Poly1305";
pub const BACKUP_KDF_ALGORITHM: &str = "PBKDF2-HMAC-SHA256";

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct BackupKdfInfo {
    pub algorithm: String,
    pub iterations: u32,
    pub salt_hex: String,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct BackupCipherInfo {
    pub name: String,
    pub nonce_hex: String,
}

/// Public envelope stored on disk / relay. All secret material lives inside
/// `ciphertext_hex` and is authenticated by the AEAD tag.
#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct MigrationBackupEnvelope {
    #[serde(default)]
    pub format: String,
    #[serde(default)]
    pub v: u32,
    #[serde(default)]
    pub kind: String,
    #[serde(default)]
    pub user_id: String,
    #[serde(default)]
    pub created_at_ms: i64,
    #[serde(default)]
    pub kdf: BackupKdfInfo,
    #[serde(default)]
    pub cipher: BackupCipherInfo,
    #[serde(default)]
    pub recovery_pub_hex: String,
    #[serde(default)]
    pub ciphertext_sha256: String,
    #[serde(default)]
    pub ciphertext_hex: String,
    #[serde(default)]
    pub tag_hex: String,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct RatchetSnapshotEntry {
    pub peer_id: String,
    pub session: DoubleRatchetSession,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct ProfileSnapshotEntry {
    pub user_id: String,
    pub nickname: String,
    pub avatar: String,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct GroupPrefsSnapshotEntry {
    pub group_id: String,
    pub prefs: GroupPrefs,
}

/// Plaintext logical payload. It is only ever serialized into memory and
/// immediately sealed with the backup-password-derived key.
#[derive(Clone, Serialize, Deserialize)]
pub struct MigrationPayload {
    pub format: String,
    pub v: u32,
    pub user_id: String,
    pub nickname: String,
    pub avatar: String,
    pub exported_at_ms: i64,
    pub identity: IdentityKeyPair,
    pub spk: SignedPreKey,
    pub opks: Vec<OneTimePreKey>,
    pub vault_key_hex: String,
    pub ratchet_sessions: Vec<RatchetSnapshotEntry>,
    pub group_states: Vec<GroupState>,
    pub my_sender_keys: Vec<SenderKeyState>,
    pub peer_sender_keys: Vec<SenderKeyRecord>,
    pub contacts: Vec<ContactRecord>,
    pub profiles: Vec<ProfileSnapshotEntry>,
    pub conversations: Vec<ConversationRecord>,
    pub messages: Vec<StoredMessage>,
    pub attachments: Vec<AttachmentRecord>,
    pub group_prefs: Vec<GroupPrefsSnapshotEntry>,
    pub left_groups: Vec<String>,
}

/// Public metadata required to upload the sealed package to the relay.
#[derive(Clone, Debug)]
pub struct SealedMigrationPackage {
    pub bytes: Vec<u8>,
    pub recovery_pub_hex: String,
    pub salt_hex: String,
    pub kdf_iterations: u32,
    pub kdf_algorithm: String,
}

fn envelope_aad(user_id: &str, created_at_ms: i64) -> String {
    format!(
        "{MIGRATION_FORMAT}\nv{MIGRATION_VERSION}\n{MIGRATION_KIND}\n{user_id}\n{created_at_ms}"
    )
}

fn ciphertext_digest(ciphertext: &[u8], tag: &[u8]) -> String {
    let mut h = Sha256::new();
    h.update(ciphertext);
    h.update(tag);
    hex::encode(h.finalize())
}

pub fn build_migration_package(
    passphrase: &str,
    payload: &MigrationPayload,
) -> anyhow::Result<SealedMigrationPackage> {
    if payload.user_id.trim().is_empty() {
        bail!("备份账号信息为空");
    }
    let aad = envelope_aad(&payload.user_id, payload.exported_at_ms);
    let mut plaintext =
        serde_json::to_vec(payload).context("serialize migration payload failed")?;
    let sealed = match seal_backup(passphrase, aad.as_bytes(), &plaintext) {
        Ok(s) => s,
        Err(BackupCryptoError::WeakPassword) => bail!("备份密码至少 8 位"),
        Err(e) => bail!("生成迁移备份失败：{e}"),
    };
    plaintext.zeroize();
    let digest = ciphertext_digest(&sealed.ciphertext, &sealed.tag);
    let envelope = MigrationBackupEnvelope {
        format: MIGRATION_FORMAT.to_string(),
        v: MIGRATION_VERSION,
        kind: MIGRATION_KIND.to_string(),
        user_id: payload.user_id.clone(),
        created_at_ms: payload.exported_at_ms,
        kdf: BackupKdfInfo {
            algorithm: BACKUP_KDF_ALGORITHM.to_string(),
            iterations: sealed.iterations,
            salt_hex: hex::encode(sealed.salt),
        },
        cipher: BackupCipherInfo {
            name: BACKUP_CIPHER_NAME.to_string(),
            nonce_hex: hex::encode(sealed.nonce),
        },
        recovery_pub_hex: hex::encode(sealed.recovery_public),
        ciphertext_sha256: digest,
        ciphertext_hex: hex::encode(&sealed.ciphertext),
        tag_hex: hex::encode(sealed.tag),
    };
    let bytes = serde_json::to_vec(&envelope).context("serialize backup envelope failed")?;
    Ok(SealedMigrationPackage {
        bytes,
        recovery_pub_hex: hex::encode(sealed.recovery_public),
        salt_hex: hex::encode(sealed.salt),
        kdf_iterations: sealed.iterations,
        kdf_algorithm: BACKUP_KDF_ALGORITHM.to_string(),
    })
}

/// Decrypts and validates a full migration package. Error strings are intended
/// for direct display to the user (without leaking any secrets).
pub fn open_migration_package(
    raw: &[u8],
    passphrase: &str,
) -> anyhow::Result<(MigrationBackupEnvelope, MigrationPayload)> {
    if raw.is_empty() {
        bail!("备份包为空");
    }
    if passphrase.chars().count() < 8 {
        bail!("备份密码至少 8 位");
    }
    let env: MigrationBackupEnvelope = serde_json::from_slice(raw)
        .map_err(|_| anyhow::anyhow!("备份文件已损坏：无法解析备份包结构"))?;
    if env.format != MIGRATION_FORMAT || env.kind != MIGRATION_KIND {
        if env.v == 1 {
            bail!("这是旧版身份密钥备份，仅包含身份密钥，不包含完整迁移密钥材料");
        }
        bail!("备份格式不受支持或备份文件已损坏");
    }
    if env.v > MIGRATION_VERSION {
        bail!(
            "备份版本不兼容：备份为 v{}，当前客户端支持 v{}，请升级客户端",
            env.v,
            MIGRATION_VERSION
        );
    }
    if env.v != MIGRATION_VERSION {
        bail!("备份版本不兼容：不支持的备份版本 v{}", env.v);
    }
    if env.user_id.trim().is_empty() || env.user_id.len() > 64 {
        bail!("备份文件已损坏：账号信息无效");
    }
    if env.kdf.algorithm != BACKUP_KDF_ALGORITHM {
        bail!("备份使用了不支持的 KDF 算法：{}", env.kdf.algorithm);
    }
    if env.cipher.name != BACKUP_CIPHER_NAME {
        bail!("备份使用了不支持的加密算法：{}", env.cipher.name);
    }
    let salt = hex::decode(&env.kdf.salt_hex).map_err(|_| anyhow::anyhow!("备份文件已损坏：盐值无效"))?;
    if salt.len() != BACKUP_SALT_LEN {
        bail!("备份文件已损坏：盐值长度无效");
    }
    let nonce = hex::decode(&env.cipher.nonce_hex).map_err(|_| anyhow::anyhow!("备份文件已损坏：随机数无效"))?;
    if nonce.len() != 12 {
        bail!("备份文件已损坏：随机数长度无效");
    }
    let tag = hex::decode(&env.tag_hex).map_err(|_| anyhow::anyhow!("备份文件已损坏：认证标签无效"))?;
    if tag.len() != BACKUP_TAG_LEN {
        bail!("备份文件已损坏：认证标签长度无效");
    }
    let ciphertext = hex::decode(&env.ciphertext_hex).map_err(|_| anyhow::anyhow!("备份文件已损坏：密文编码无效"))?;
    if ciphertext.is_empty() {
        bail!("备份包为空");
    }
    if env.recovery_pub_hex.len() != 64 || hex::decode(&env.recovery_pub_hex).map(|v| v.len()).unwrap_or(0) != 32 {
        bail!("备份文件已损坏：恢复公钥无效");
    }
    let digest = ciphertext_digest(&ciphertext, &tag);
    if digest != env.ciphertext_sha256.to_lowercase() {
        bail!("备份已损坏或被篡改（完整性校验失败）");
    }
    let aad = envelope_aad(&env.user_id, env.created_at_ms);
    let mut plaintext = match open_backup(
        passphrase,
        aad.as_bytes(),
        &salt,
        &nonce,
        env.kdf.iterations,
        &ciphertext,
        &tag,
    ) {
        Ok(pt) => pt,
        Err(BackupCryptoError::WeakPassword) => bail!("备份密码至少 8 位"),
        Err(BackupCryptoError::InvalidParameters) => bail!("备份参数无效或版本不兼容"),
        Err(BackupCryptoError::DecryptFailed) => bail!("备份密码错误，或备份数据已损坏/被篡改"),
    };
    let derived_recovery = recovery_public_from_password(passphrase, &salt, env.kdf.iterations)
        .map_err(|_| anyhow::anyhow!("备份参数无效"))?;
    if hex::encode(derived_recovery) != env.recovery_pub_hex.to_lowercase() {
        plaintext.zeroize();
        bail!("备份元数据被篡改（恢复公钥不匹配）");
    }
    let payload: MigrationPayload = match serde_json::from_slice(&plaintext) {
        Ok(p) => p,
        Err(_) => {
            plaintext.zeroize();
            bail!("备份内容已损坏或版本不兼容");
        }
    };
    plaintext.zeroize();
    if payload.format != MIGRATION_FORMAT || payload.v != MIGRATION_VERSION {
        bail!("备份内容版本不兼容");
    }
    if payload.user_id != env.user_id {
        bail!("备份文件已损坏：账号信息不一致");
    }
    verify_identity_binding(
        &payload.identity.sign_public,
        &payload.identity.dh_public,
        &payload.identity.binding_signature,
    )
    .map_err(|_| anyhow::anyhow!("备份身份密钥校验失败"))?;
    let vault = hex::decode(&payload.vault_key_hex).map_err(|_| anyhow::anyhow!("备份文件已损坏：本地数据库密钥无效"))?;
    if vault.len() != 32 {
        bail!("备份文件已损坏：本地数据库密钥长度无效");
    }
    Ok((env, payload))
}

/// Small validation helper shared by restore/upload code paths without
/// decrypting twice in callers that only need metadata.
pub fn validate_envelope_header(raw: &[u8]) -> anyhow::Result<MigrationBackupEnvelope> {
    let env: MigrationBackupEnvelope = serde_json::from_slice(raw)
        .map_err(|_| anyhow::anyhow!("备份文件已损坏：无法解析备份包结构"))?;
    if env.format != MIGRATION_FORMAT || env.kind != MIGRATION_KIND {
        bail!("备份格式不受支持或备份文件已损坏");
    }
    if env.v != MIGRATION_VERSION {
        bail!("备份版本不兼容：备份为 v{}，当前客户端支持 v{}", env.v, MIGRATION_VERSION);
    }
    Ok(env)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crypto_e2ee::identity::IdentityKeyPair;

    fn sample_payload() -> MigrationPayload {
        let id = IdentityKeyPair::generate();
        let spk = SignedPreKey::generate(1, &id);
        let opks = vec![OneTimePreKey::generate(1)];
        MigrationPayload {
            format: MIGRATION_FORMAT.into(),
            v: MIGRATION_VERSION,
            user_id: "alice".into(),
            nickname: "Alice".into(),
            avatar: "".into(),
            exported_at_ms: 1_700_000_000_000,
            identity: id,
            spk,
            opks,
            vault_key_hex: hex::encode([7u8; 32]),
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

    fn expect_open_err(
        raw: &[u8],
        pass: &str,
    ) -> anyhow::Error {
        match open_migration_package(raw, pass) {
            Ok(_) => panic!("expected backup open error"),
            Err(e) => e,
        }
    }

    #[test]
    fn roundtrip_and_wrong_password_and_tamper() {
        let payload = sample_payload();
        let pkg = build_migration_package("correct horse battery", &payload).unwrap();
        let (env, opened) = open_migration_package(&pkg.bytes, "correct horse battery").unwrap();
        assert_eq!(env.v, 2);
        assert_eq!(opened.user_id, "alice");
        assert_eq!(opened.identity.sign_public, payload.identity.sign_public);
        assert_eq!(opened.vault_key_hex, payload.vault_key_hex);

        let err = expect_open_err(&pkg.bytes, "wrong horse battery");
        assert!(err.to_string().contains("密码错误") || err.to_string().contains("篡改"));

        let mut tampered: MigrationBackupEnvelope = serde_json::from_slice(&pkg.bytes).unwrap();
        let mut ct = hex::decode(&tampered.ciphertext_hex).unwrap();
        ct[0] ^= 0xff;
        tampered.ciphertext_hex = hex::encode(ct);
        let bytes = serde_json::to_vec(&tampered).unwrap();
        let err = expect_open_err(&bytes, "correct horse battery");
        assert!(err.to_string().contains("完整性") || err.to_string().contains("篡改"));
    }

    #[test]
    fn rejects_incompatible_version_and_corrupt_json() {
        let payload = sample_payload();
        let pkg = build_migration_package("correct horse battery", &payload).unwrap();
        let mut env: MigrationBackupEnvelope = serde_json::from_slice(&pkg.bytes).unwrap();
        env.v = 99;
        let bytes = serde_json::to_vec(&env).unwrap();
        let err = expect_open_err(&bytes, "correct horse battery");
        assert!(err.to_string().contains("版本不兼容"));

        let err = expect_open_err(b"{not json", "correct horse battery");
        assert!(err.to_string().contains("损坏"));
        let err = expect_open_err(b"", "correct horse battery");
        assert!(err.to_string().contains("空"));
    }
}
