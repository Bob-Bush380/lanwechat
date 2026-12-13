use chacha20poly1305::aead::{Aead, KeyInit, Payload};
use chacha20poly1305::{ChaCha20Poly1305, Nonce};
use rand::rngs::OsRng;
use rand::RngCore;
use serde::{Deserialize, Serialize};
use zeroize::{Zeroize, ZeroizeOnDrop};

use crate::CryptoError;

pub const DEFAULT_CHUNK_SIZE: u32 = 1024 * 1024; // 1 MiB

#[derive(Clone, Serialize, Deserialize, Zeroize, ZeroizeOnDrop)]
pub struct FileCryptoHeader {
    pub file_uuid: [u8; 16],
    pub file_key: [u8; 32],
    pub base_nonce: [u8; 12],
    pub chunk_size: u32,
    pub total_size: u64,
}

impl FileCryptoHeader {
    pub fn generate(file_uuid: [u8; 16], total_size: u64, chunk_size: u32) -> Self {
        let mut file_key = [0u8; 32];
        let mut base_nonce = [0u8; 12];
        OsRng.fill_bytes(&mut file_key);
        OsRng.fill_bytes(&mut base_nonce);
        Self {
            file_uuid,
            file_key,
            base_nonce,
            chunk_size,
            total_size,
        }
    }

    fn chunk_nonce(&self, chunk_index: u64) -> [u8; 12] {
        let mut n = self.base_nonce;
        let idx_bytes = chunk_index.to_be_bytes();
        for i in 0..8 {
            n[4 + i] ^= idx_bytes[i];
        }
        n
    }

    fn chunk_aad(&self, chunk_index: u64, is_last: bool) -> Vec<u8> {
        let mut aad = Vec::with_capacity(16 + 8 + 8 + 1);
        aad.extend_from_slice(&self.file_uuid);
        aad.extend_from_slice(&chunk_index.to_be_bytes());
        aad.extend_from_slice(&self.total_size.to_be_bytes());
        aad.push(u8::from(is_last));
        aad
    }

    pub fn encrypt_chunk(
        &self,
        chunk_index: u64,
        is_last: bool,
        plaintext: &[u8],
    ) -> Result<Vec<u8>, CryptoError> {
        let cipher = ChaCha20Poly1305::new_from_slice(&self.file_key)
            .map_err(|_| CryptoError::InvalidKeyLength)?;
        let nonce = self.chunk_nonce(chunk_index);
        let aad = self.chunk_aad(chunk_index, is_last);
        cipher
            .encrypt(
                Nonce::from_slice(&nonce),
                Payload {
                    msg: plaintext,
                    aad: &aad,
                },
            )
            .map_err(|_| CryptoError::DecryptionFailed)
    }

    pub fn decrypt_chunk(
        &self,
        chunk_index: u64,
        is_last: bool,
        ciphertext: &[u8],
    ) -> Result<Vec<u8>, CryptoError> {
        let cipher = ChaCha20Poly1305::new_from_slice(&self.file_key)
            .map_err(|_| CryptoError::InvalidKeyLength)?;
        let nonce = self.chunk_nonce(chunk_index);
        let aad = self.chunk_aad(chunk_index, is_last);
        cipher
            .decrypt(
                Nonce::from_slice(&nonce),
                Payload {
                    msg: ciphertext,
                    aad: &aad,
                },
            )
            .map_err(|_| CryptoError::DecryptionFailed)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn chunk_aead_detects_tampering_reordering_and_truncation() {
        let hdr = FileCryptoHeader::generate([7u8; 16], 2048, 1024);
        let c0 = hdr.encrypt_chunk(0, false, &[0xAAu8; 1024]).unwrap();
        let c1 = hdr.encrypt_chunk(1, true, &[0xBBu8; 1024]).unwrap();

        assert_eq!(hdr.decrypt_chunk(0, false, &c0).unwrap(), vec![0xAAu8; 1024]);
        assert_eq!(hdr.decrypt_chunk(1, true, &c1).unwrap(), vec![0xBBu8; 1024]);

        // 1-byte tamper
        let mut tampered = c0.clone();
        tampered[10] ^= 0x01;
        assert!(hdr.decrypt_chunk(0, false, &tampered).is_err());

        // Reorder (chunk 1 decrypted as index 0)
        assert!(hdr.decrypt_chunk(0, false, &c1).is_err());

        // Truncation flag mismatch (is_last=true on chunk 0)
        assert!(hdr.decrypt_chunk(0, true, &c0).is_err());
    }
}
