//! Signal-style End-to-End Encryption primitives & state machines:
//! - Ed25519/X25519 Identity Binding & 60-digit Safety Number
//! - X3DH asynchronous session initialization
//! - Double Ratchet (1-to-1)
//! - Sender Keys + Signed Group Epoch (Group)
//! - Streaming Chunked ChaCha20-Poly1305 AEAD (Media & Files)

pub mod backup;
pub mod chunk_aead;
pub mod double_ratchet;
pub mod identity;
pub mod sender_keys;
pub mod x3dh;

use thiserror::Error;

#[derive(Debug, Error)]
pub enum CryptoError {
    #[error("signature verification failed")]
    InvalidSignature,
    #[error("decryption authentication failed")]
    DecryptionFailed,
    #[error("invalid key material length")]
    InvalidKeyLength,
    #[error("skipped message key limit exceeded")]
    MaxSkippedKeysExceeded,
    #[error("invalid group epoch progression")]
    InvalidGroupEpoch,
}

pub fn crypto_engine_version() -> &'static str {
    env!("CARGO_PKG_VERSION")
}
