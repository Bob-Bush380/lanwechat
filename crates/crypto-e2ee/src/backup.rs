//! Cross-device encrypted migration backup primitives.
//!
//! Two independent secrets are derived from the user's *backup password*:
//! - a symmetric encryption key (HKDF from PBKDF2-HMAC-SHA256 output) used to
//!   seal the migration payload with ChaCha20-Poly1305;
//! - an Ed25519 recovery signing key used only to authenticate downloads of the
//!   encrypted package on a brand-new device. The relay stores only its public
//!   half, so the backup password itself never leaves the client.
//!
//! Argon2id is not available in the existing offline dependency set, therefore
//! PBKDF2-HMAC-SHA256 with a high iteration count is used as the permitted
//! fallback.

use chacha20poly1305::aead::{Aead, KeyInit, Payload};
use chacha20poly1305::{ChaCha20Poly1305, Nonce};
use ed25519_dalek::{Signer, SigningKey};
use hkdf::Hkdf;
use hmac::{Hmac, Mac};
use rand::rngs::OsRng;
use rand::RngCore;
use sha2::Sha256;
use thiserror::Error;
use zeroize::Zeroize;

pub const KDF_ALGORITHM: &str = "PBKDF2-HMAC-SHA256";
/// OWASP-style PBKDF2-HMAC-SHA256 work factor (Argon2id fallback).
pub const KDF_ITERATIONS: u32 = 210_000;
pub const MIN_KDF_ITERATIONS: u32 = 100_000;
pub const MAX_KDF_ITERATIONS: u32 = 1_000_000;
pub const SALT_LEN: usize = 16;
pub const NONCE_LEN: usize = 12;
pub const TAG_LEN: usize = 16;

#[derive(Debug, Error, PartialEq, Eq)]
pub enum BackupCryptoError {
    #[error("backup password must be at least 8 characters")]
    WeakPassword,
    #[error("invalid backup KDF parameters")]
    InvalidParameters,
    #[error("backup decryption failed (wrong password or corrupted data)")]
    DecryptFailed,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SealedBackup {
    pub salt: [u8; SALT_LEN],
    pub nonce: [u8; NONCE_LEN],
    pub iterations: u32,
    pub ciphertext: Vec<u8>,
    pub tag: [u8; TAG_LEN],
    pub recovery_public: [u8; 32],
}

pub struct RecoveryKey {
    signing: SigningKey,
}

impl RecoveryKey {
    pub fn public_bytes(&self) -> [u8; 32] {
        self.signing.verifying_key().to_bytes()
    }

    pub fn sign(&self, message: &[u8]) -> Vec<u8> {
        self.signing.sign(message).to_bytes().to_vec()
    }
}

fn pbkdf2_sha256(password: &[u8], salt: &[u8], iterations: u32) -> [u8; 32] {
    type HmacSha256 = Hmac<Sha256>;
    let mut u = {
        let mut mac = <HmacSha256 as Mac>::new_from_slice(password).expect("hmac accepts key");
        mac.update(salt);
        mac.update(&1u32.to_be_bytes());
        let res = mac.finalize().into_bytes();
        let mut arr = [0u8; 32];
        arr.copy_from_slice(&res);
        arr
    };
    let mut out = u;
    for _ in 1..iterations {
        let mut mac = <HmacSha256 as Mac>::new_from_slice(password).expect("hmac accepts key");
        mac.update(&u);
        let res = mac.finalize().into_bytes();
        u.copy_from_slice(&res);
        for (o, b) in out.iter_mut().zip(u.iter()) {
            *o ^= *b;
        }
    }
    u.zeroize();
    out
}

fn split_keys(master: &[u8; 32]) -> ([u8; 32], SigningKey) {
    let hk = Hkdf::<Sha256>::new(Some(b"LANWECHAT_MIGRATION_BACKUP_V2"), master);
    let mut enc_key = [0u8; 32];
    hk.expand(b"encryption-key", &mut enc_key)
        .expect("fixed-length HKDF output");
    let mut recovery_seed = [0u8; 32];
    hk.expand(b"recovery-signing-key", &mut recovery_seed)
        .expect("fixed-length HKDF output");
    let signing = SigningKey::from_bytes(&recovery_seed);
    recovery_seed.zeroize();
    (enc_key, signing)
}

fn derive_master(password: &str, salt: &[u8], iterations: u32) -> Result<[u8; 32], BackupCryptoError> {
    if password.chars().count() < 8 {
        return Err(BackupCryptoError::WeakPassword);
    }
    if !(MIN_KDF_ITERATIONS..=MAX_KDF_ITERATIONS).contains(&iterations)
        || salt.len() != SALT_LEN
    {
        return Err(BackupCryptoError::InvalidParameters);
    }
    Ok(pbkdf2_sha256(password.as_bytes(), salt, iterations))
}

/// Derives the recovery signing key for authenticating old-backup downloads
/// from a new device. Salt and iteration count are public envelope metadata.
pub fn recovery_key_from_password(
    password: &str,
    salt: &[u8],
    iterations: u32,
) -> Result<RecoveryKey, BackupCryptoError> {
    let master = derive_master(password, salt, iterations)?;
    let (mut enc_key, signing) = split_keys(&master);
    enc_key.zeroize();
    Ok(RecoveryKey { signing })
}

pub fn recovery_public_from_password(
    password: &str,
    salt: &[u8],
    iterations: u32,
) -> Result<[u8; 32], BackupCryptoError> {
    let key = recovery_key_from_password(password, salt, iterations)?;
    Ok(key.public_bytes())
}

pub fn seal_backup(
    password: &str,
    associated_data: &[u8],
    plaintext: &[u8],
) -> Result<SealedBackup, BackupCryptoError> {
    if password.chars().count() < 8 {
        return Err(BackupCryptoError::WeakPassword);
    }
    let mut salt = [0u8; SALT_LEN];
    let mut nonce = [0u8; NONCE_LEN];
    OsRng.fill_bytes(&mut salt);
    OsRng.fill_bytes(&mut nonce);
    let iterations = KDF_ITERATIONS;
    let master = derive_master(password, &salt, iterations)?;
    let (mut enc_key, signing) = split_keys(&master);
    let recovery_public = signing.verifying_key().to_bytes();
    let cipher = ChaCha20Poly1305::new_from_slice(&enc_key)
        .map_err(|_| BackupCryptoError::InvalidParameters)?;
    let sealed = cipher
        .encrypt(
            Nonce::from_slice(&nonce),
            Payload {
                msg: plaintext,
                aad: associated_data,
            },
        )
        .map_err(|_| BackupCryptoError::DecryptFailed)?;
    enc_key.zeroize();
    drop(signing);
    if sealed.len() < TAG_LEN {
        return Err(BackupCryptoError::DecryptFailed);
    }
    let (ct, tag_slice) = sealed.split_at(sealed.len() - TAG_LEN);
    let mut tag = [0u8; TAG_LEN];
    tag.copy_from_slice(tag_slice);
    Ok(SealedBackup {
        salt,
        nonce,
        iterations,
        ciphertext: ct.to_vec(),
        tag,
        recovery_public,
    })
}

#[allow(clippy::too_many_arguments)]
pub fn open_backup(
    password: &str,
    associated_data: &[u8],
    salt: &[u8],
    nonce: &[u8],
    iterations: u32,
    ciphertext: &[u8],
    tag: &[u8],
) -> Result<Vec<u8>, BackupCryptoError> {
    if nonce.len() != NONCE_LEN || tag.len() != TAG_LEN {
        return Err(BackupCryptoError::InvalidParameters);
    }
    let master = derive_master(password, salt, iterations)?;
    let (mut enc_key, signing) = split_keys(&master);
    let _ = signing;
    let cipher = ChaCha20Poly1305::new_from_slice(&enc_key)
        .map_err(|_| BackupCryptoError::InvalidParameters)?;
    let mut combined = Vec::with_capacity(ciphertext.len() + TAG_LEN);
    combined.extend_from_slice(ciphertext);
    combined.extend_from_slice(tag);
    let plaintext = cipher
        .decrypt(
            Nonce::from_slice(nonce),
            Payload {
                msg: &combined,
                aad: associated_data,
            },
        )
        .map_err(|_| BackupCryptoError::DecryptFailed);
    enc_key.zeroize();
    plaintext
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn seal_open_roundtrip_and_recovery_identity() {
        let sealed = seal_backup("correct horse", b"meta-aad", b"secret payload").unwrap();
        let key = recovery_key_from_password("correct horse", &sealed.salt, sealed.iterations)
            .unwrap();
        assert_eq!(key.public_bytes(), sealed.recovery_public);
        let pt = open_backup(
            "correct horse",
            b"meta-aad",
            &sealed.salt,
            &sealed.nonce,
            sealed.iterations,
            &sealed.ciphertext,
            &sealed.tag,
        )
        .unwrap();
        assert_eq!(pt, b"secret payload");
    }

    #[test]
    fn wrong_password_and_tamper_fail() {
        let sealed = seal_backup("correct horse", b"aad", b"secret").unwrap();
        assert_eq!(
            open_backup(
                "wrong horse",
                b"aad",
                &sealed.salt,
                &sealed.nonce,
                sealed.iterations,
                &sealed.ciphertext,
                &sealed.tag
            ),
            Err(BackupCryptoError::DecryptFailed)
        );
        let mut ct = sealed.ciphertext.clone();
        ct[0] ^= 1;
        assert!(open_backup(
            "correct horse",
            b"aad",
            &sealed.salt,
            &sealed.nonce,
            sealed.iterations,
            &ct,
            &sealed.tag
        )
        .is_err());
        assert!(open_backup(
            "correct horse",
            b"different aad",
            &sealed.salt,
            &sealed.nonce,
            sealed.iterations,
            &sealed.ciphertext,
            &sealed.tag
        )
        .is_err());
    }

    #[test]
    fn rejects_weak_password_and_invalid_iterations() {
        assert_eq!(
            seal_backup("short", b"", b"x"),
            Err(BackupCryptoError::WeakPassword)
        );
        assert_eq!(
            open_backup("long-enough", b"", &[0; 16], &[0; 12], 10, &[], &[0; 16]),
            Err(BackupCryptoError::InvalidParameters)
        );
    }
}
