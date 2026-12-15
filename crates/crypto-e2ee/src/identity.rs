use chacha20poly1305::aead::{Aead, KeyInit, Payload};
use chacha20poly1305::{ChaCha20Poly1305, Nonce};
use ed25519_dalek::{Signature, Signer, SigningKey, Verifier, VerifyingKey};
use hmac::Hmac;
use rand::rngs::OsRng;
use rand::RngCore;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256, Sha512};
use x25519_dalek::{PublicKey as X25519PublicKey, StaticSecret as X25519StaticSecret};
use zeroize::{Zeroize, ZeroizeOnDrop};

use crate::CryptoError;

const IDENTITY_BINDING_DOMAIN: &[u8] = b"LANWECHAT_IDENTITY_BINDING_V1";
const SPK_DOMAIN: &[u8] = b"LANWECHAT_SPK_V1";

#[derive(Clone, Serialize, Deserialize)]
pub struct IdentityKeyPair {
    pub sign_secret: [u8; 32],
    pub sign_public: [u8; 32],
    pub dh_secret: [u8; 32],
    pub dh_public: [u8; 32],
    pub binding_signature: Vec<u8>,
}

impl Zeroize for IdentityKeyPair {
    fn zeroize(&mut self) {
        self.sign_secret.zeroize();
        self.dh_secret.zeroize();
    }
}

impl Drop for IdentityKeyPair {
    fn drop(&mut self) {
        self.zeroize();
    }
}

impl IdentityKeyPair {
    pub fn generate() -> Self {
        let sign_key = SigningKey::generate(&mut OsRng);
        let sign_pub = sign_key.verifying_key().to_bytes();

        let dh_key = X25519StaticSecret::random_from_rng(OsRng);
        let dh_pub = X25519PublicKey::from(&dh_key).to_bytes();

        let mut msg = Vec::with_capacity(IDENTITY_BINDING_DOMAIN.len() + 32);
        msg.extend_from_slice(IDENTITY_BINDING_DOMAIN);
        msg.extend_from_slice(&dh_pub);
        let sig = sign_key.sign(&msg);

        Self {
            sign_secret: sign_key.to_bytes(),
            sign_public: sign_pub,
            dh_secret: dh_key.to_bytes(),
            dh_public: dh_pub,
            binding_signature: sig.to_bytes().to_vec(),
        }
    }

    pub fn sign(&self, message: &[u8]) -> Vec<u8> {
        let key = SigningKey::from_bytes(&self.sign_secret);
        key.sign(message).to_bytes().to_vec()
    }

    pub fn dh_static_secret(&self) -> X25519StaticSecret {
        X25519StaticSecret::from(self.dh_secret)
    }

    /// Export encrypted identity backup protected by user passphrase (PBKDF2-HMAC-SHA256 + ChaCha20-Poly1305).
    pub fn export_encrypted_backup(&self, passphrase: &str) -> Result<Vec<u8>, CryptoError> {
        let mut salt = [0u8; 16];
        let mut nonce_bytes = [0u8; 12];
        OsRng.fill_bytes(&mut salt);
        OsRng.fill_bytes(&mut nonce_bytes);

        let key = derive_backup_key(passphrase.as_bytes(), &salt);
        let plaintext = serde_json::to_vec(self).map_err(|_| CryptoError::InvalidKeyLength)?;
        let cipher = ChaCha20Poly1305::new_from_slice(&key).map_err(|_| CryptoError::InvalidKeyLength)?;
        let ct = cipher
            .encrypt(
                Nonce::from_slice(&nonce_bytes),
                Payload {
                    msg: &plaintext,
                    aad: b"LANWECHAT_KEY_BACKUP_V1",
                },
            )
            .map_err(|_| CryptoError::DecryptionFailed)?;

        let mut out = Vec::with_capacity(4 + 16 + 12 + ct.len());
        out.extend_from_slice(b"WXK1");
        out.extend_from_slice(&salt);
        out.extend_from_slice(&nonce_bytes);
        out.extend_from_slice(&ct);
        Ok(out)
    }

    pub fn import_encrypted_backup(blob: &[u8], passphrase: &str) -> Result<Self, CryptoError> {
        if blob.len() < 4 + 16 + 12 + 16 || &blob[..4] != b"WXK1" {
            return Err(CryptoError::DecryptionFailed);
        }
        let salt = &blob[4..20];
        let nonce_bytes = &blob[20..32];
        let ct = &blob[32..];
        let key = derive_backup_key(passphrase.as_bytes(), salt);
        let cipher = ChaCha20Poly1305::new_from_slice(&key).map_err(|_| CryptoError::InvalidKeyLength)?;
        let pt = cipher
            .decrypt(
                Nonce::from_slice(nonce_bytes),
                Payload {
                    msg: ct,
                    aad: b"LANWECHAT_KEY_BACKUP_V1",
                },
            )
            .map_err(|_| CryptoError::DecryptionFailed)?;

        let id: IdentityKeyPair =
            serde_json::from_slice(&pt).map_err(|_| CryptoError::DecryptionFailed)?;
        verify_identity_binding(&id.sign_public, &id.dh_public, &id.binding_signature)?;
        Ok(id)
    }
}

fn derive_backup_key(passphrase: &[u8], salt: &[u8]) -> [u8; 32] {
    // 100,000-round PBKDF2-HMAC-SHA256
    use hmac::Mac;
    type HmacSha256 = Hmac<Sha256>;

    let mut u = {
        let mut mac = <HmacSha256 as Mac>::new_from_slice(passphrase).expect("hmac key");
        mac.update(salt);
        mac.update(&1u32.to_be_bytes());
        let res = mac.finalize().into_bytes();
        let mut arr = [0u8; 32];
        arr.copy_from_slice(&res);
        arr
    };
    let mut out = u;
    for _ in 1..100_000 {
        let mut mac = <HmacSha256 as Mac>::new_from_slice(passphrase).expect("hmac key");
        mac.update(&u);
        let res = mac.finalize().into_bytes();
        u.copy_from_slice(&res);
        for (o, b) in out.iter_mut().zip(u.iter()) {
            *o ^= *b;
        }
    }
    out
}

pub fn verify_identity_binding(
    ik_sign_pub: &[u8; 32],
    ik_dh_pub: &[u8; 32],
    binding_sig: &[u8],
) -> Result<(), CryptoError> {
    let vk = VerifyingKey::from_bytes(ik_sign_pub).map_err(|_| CryptoError::InvalidSignature)?;
    let sig = Signature::from_slice(binding_sig).map_err(|_| CryptoError::InvalidSignature)?;
    let mut msg = Vec::with_capacity(IDENTITY_BINDING_DOMAIN.len() + 32);
    msg.extend_from_slice(IDENTITY_BINDING_DOMAIN);
    msg.extend_from_slice(ik_dh_pub);
    vk.verify(&msg, &sig)
        .map_err(|_| CryptoError::InvalidSignature)
}

/// Verifies an arbitrary message signed by an Ed25519 identity public key.
pub fn verify_identity_signature(
    ik_sign_pub: &[u8; 32],
    message: &[u8],
    signature: &[u8],
) -> Result<(), CryptoError> {
    let vk = VerifyingKey::from_bytes(ik_sign_pub).map_err(|_| CryptoError::InvalidSignature)?;
    let sig = Signature::from_slice(signature).map_err(|_| CryptoError::InvalidSignature)?;
    vk.verify(message, &sig)
        .map_err(|_| CryptoError::InvalidSignature)
}

#[derive(Clone, Serialize, Deserialize, Zeroize, ZeroizeOnDrop)]
pub struct SignedPreKey {
    pub spk_id: u32,
    pub secret: [u8; 32],
    pub public: [u8; 32],
    pub signature: Vec<u8>,
}

impl SignedPreKey {
    pub fn generate(spk_id: u32, identity: &IdentityKeyPair) -> Self {
        let secret = X25519StaticSecret::random_from_rng(OsRng);
        let public = X25519PublicKey::from(&secret).to_bytes();

        let mut msg = Vec::with_capacity(SPK_DOMAIN.len() + 4 + 32);
        msg.extend_from_slice(SPK_DOMAIN);
        msg.extend_from_slice(&spk_id.to_be_bytes());
        msg.extend_from_slice(&public);
        let signature = identity.sign(&msg);

        Self {
            spk_id,
            secret: secret.to_bytes(),
            public,
            signature,
        }
    }

    pub fn dh_static_secret(&self) -> X25519StaticSecret {
        X25519StaticSecret::from(self.secret)
    }
}

#[derive(Clone, Serialize, Deserialize, Zeroize, ZeroizeOnDrop)]
pub struct OneTimePreKey {
    pub opk_id: u32,
    pub secret: [u8; 32],
    pub public: [u8; 32],
}

impl OneTimePreKey {
    pub fn generate(opk_id: u32) -> Self {
        let secret = X25519StaticSecret::random_from_rng(OsRng);
        let public = X25519PublicKey::from(&secret).to_bytes();
        Self {
            opk_id,
            secret: secret.to_bytes(),
            public,
        }
    }

    pub fn dh_static_secret(&self) -> X25519StaticSecret {
        X25519StaticSecret::from(self.secret)
    }
}

#[derive(Clone, Debug)]
pub struct PreKeyBundle {
    pub ik_sign_pub: [u8; 32],
    pub ik_dh_pub: [u8; 32],
    pub identity_binding_sig: Vec<u8>,
    pub spk_id: u32,
    pub spk_pub: [u8; 32],
    pub spk_sig: Vec<u8>,
    pub opk: Option<(u32, [u8; 32])>,
}

impl PreKeyBundle {
    pub fn verify(&self) -> Result<(), CryptoError> {
        verify_identity_binding(&self.ik_sign_pub, &self.ik_dh_pub, &self.identity_binding_sig)?;
        let vk =
            VerifyingKey::from_bytes(&self.ik_sign_pub).map_err(|_| CryptoError::InvalidSignature)?;
        let sig =
            Signature::from_slice(&self.spk_sig).map_err(|_| CryptoError::InvalidSignature)?;
        let mut msg = Vec::with_capacity(SPK_DOMAIN.len() + 4 + 32);
        msg.extend_from_slice(SPK_DOMAIN);
        msg.extend_from_slice(&self.spk_id.to_be_bytes());
        msg.extend_from_slice(&self.spk_pub);
        vk.verify(&msg, &sig)
            .map_err(|_| CryptoError::InvalidSignature)
    }
}

/// Generates a Signal-style 60-digit Safety Number (12 groups of 5 digits)
/// from both parties' canonical identity tuples.
pub fn compute_safety_number(
    user_a: &str,
    ik_sign_a: &[u8; 32],
    ik_dh_a: &[u8; 32],
    user_b: &str,
    ik_sign_b: &[u8; 32],
    ik_dh_b: &[u8; 32],
) -> String {
    fn fingerprint_part(user: &str, sign_pub: &[u8; 32], dh_pub: &[u8; 32]) -> [u8; 30] {
        let mut h = Sha512::new();
        h.update(b"LANWECHAT_SAFETY_V1");
        h.update(user.as_bytes());
        h.update(sign_pub);
        h.update(dh_pub);
        let mut digest: [u8; 64] = h.finalize().into();

        for _ in 0..5199 {
            let mut nh = Sha512::new();
            nh.update(digest);
            nh.update(sign_pub);
            nh.update(dh_pub);
            digest = nh.finalize().into();
        }
        let mut out = [0u8; 30];
        out.copy_from_slice(&digest[..30]);
        out
    }

    let fp_a = fingerprint_part(user_a, ik_sign_a, ik_dh_a);
    let fp_b = fingerprint_part(user_b, ik_sign_b, ik_dh_b);

    let (first, second) = if (user_a, ik_sign_a) <= (user_b, ik_sign_b) {
        (fp_a, fp_b)
    } else {
        (fp_b, fp_a)
    };

    let mut digits = String::with_capacity(71);
    for (idx, chunk) in first.chunks_exact(5).chain(second.chunks_exact(5)).enumerate() {
        if idx > 0 {
            digits.push(' ');
        }
        let val = ((chunk[0] as u64) << 32)
            | ((chunk[1] as u64) << 24)
            | ((chunk[2] as u64) << 16)
            | ((chunk[3] as u64) << 8)
            | (chunk[4] as u64);
        digits.push_str(&format!("{:05}", val % 100_000));
    }
    digits
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn identity_binding_and_backup_roundtrip() {
        let id = IdentityKeyPair::generate();
        verify_identity_binding(&id.sign_public, &id.dh_public, &id.binding_signature).unwrap();

        let spk = SignedPreKey::generate(1, &id);
        let bundle = PreKeyBundle {
            ik_sign_pub: id.sign_public,
            ik_dh_pub: id.dh_public,
            identity_binding_sig: id.binding_signature.clone(),
            spk_id: spk.spk_id,
            spk_pub: spk.public,
            spk_sig: spk.signature.clone(),
            opk: None,
        };
        bundle.verify().unwrap();

        let backup = id.export_encrypted_backup("strong-pass-123").unwrap();
        let restored = IdentityKeyPair::import_encrypted_backup(&backup, "strong-pass-123").unwrap();
        assert_eq!(id.sign_public, restored.sign_public);
        assert_eq!(id.dh_public, restored.dh_public);
        assert!(IdentityKeyPair::import_encrypted_backup(&backup, "wrong").is_err());
    }

    #[test]
    fn safety_number_is_symmetric_and_60_digits() {
        let a = IdentityKeyPair::generate();
        let b = IdentityKeyPair::generate();
        let s1 = compute_safety_number("alice", &a.sign_public, &a.dh_public, "bob", &b.sign_public, &b.dh_public);
        let s2 = compute_safety_number("bob", &b.sign_public, &b.dh_public, "alice", &a.sign_public, &a.dh_public);
        assert_eq!(s1, s2);
        assert_eq!(s1.split(' ').count(), 12);
    }
}
