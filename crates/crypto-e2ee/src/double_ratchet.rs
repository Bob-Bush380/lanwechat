use std::collections::HashMap;
use std::time::{SystemTime, UNIX_EPOCH};

use chacha20poly1305::aead::{Aead, KeyInit, Payload};
use chacha20poly1305::{ChaCha20Poly1305, Nonce};
use hkdf::Hkdf;
use hmac::{Hmac, Mac};
use rand::rngs::OsRng;
use serde::{Deserialize, Serialize};
use sha2::Sha256;
use x25519_dalek::{PublicKey as X25519PublicKey, StaticSecret as X25519StaticSecret};
use zeroize::{Zeroize, ZeroizeOnDrop};

use crate::CryptoError;

pub const MAX_SKIP: u32 = 2000;

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct RatchetCipherMessage {
    pub dh_pub: [u8; 32],
    pub pn: u32,
    pub n: u32,
    pub ciphertext: Vec<u8>,
}

#[derive(Clone, Serialize, Deserialize, Zeroize, ZeroizeOnDrop)]
struct SkippedKeyEntry {
    msg_key: [u8; 32],
    stored_at_secs: u64,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct DoubleRatchetSession {
    dh_s_priv: [u8; 32],
    dh_s_pub: [u8; 32],
    dh_r: Option<[u8; 32]>,
    rk: [u8; 32],
    ck_s: Option<[u8; 32]>,
    ck_r: Option<[u8; 32]>,
    ns: u32,
    nr: u32,
    pn: u32,
    ad: Vec<u8>,
    skipped: HashMap<([u8; 32], u32), SkippedKeyEntry>,
}

impl Zeroize for DoubleRatchetSession {
    fn zeroize(&mut self) {
        self.dh_s_priv.zeroize();
        self.rk.zeroize();
        if let Some(ref mut k) = self.ck_s {
            k.zeroize();
        }
        if let Some(ref mut k) = self.ck_r {
            k.zeroize();
        }
        for (_, v) in self.skipped.iter_mut() {
            v.zeroize();
        }
    }
}

impl Drop for DoubleRatchetSession {
    fn drop(&mut self) {
        self.zeroize();
    }
}

fn now_secs() -> u64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or(0)
}

fn kdf_rk(rk: &[u8; 32], dh_out: &[u8; 32]) -> Result<([u8; 32], [u8; 32]), CryptoError> {
    let hk = Hkdf::<Sha256>::new(Some(rk), dh_out);
    let mut okm = [0u8; 64];
    hk.expand(b"LANWECHAT_DR_RK_V1", &mut okm)
        .map_err(|_| CryptoError::InvalidKeyLength)?;
    let mut new_rk = [0u8; 32];
    let mut new_ck = [0u8; 32];
    new_rk.copy_from_slice(&okm[..32]);
    new_ck.copy_from_slice(&okm[32..]);
    okm.zeroize();
    Ok((new_rk, new_ck))
}

fn kdf_ck(ck: &[u8; 32]) -> ([u8; 32], [u8; 32]) {
    type HmacSha256 = Hmac<Sha256>;

    let mut mac_mk = <HmacSha256 as Mac>::new_from_slice(ck).expect("hmac key");
    mac_mk.update(&[0x01]);
    let mk_bytes = mac_mk.finalize().into_bytes();

    let mut mac_ck = <HmacSha256 as Mac>::new_from_slice(ck).expect("hmac key");
    mac_ck.update(&[0x02]);
    let next_ck_bytes = mac_ck.finalize().into_bytes();

    let mut mk = [0u8; 32];
    let mut next_ck = [0u8; 32];
    mk.copy_from_slice(&mk_bytes);
    next_ck.copy_from_slice(&next_ck_bytes);
    (next_ck, mk)
}

fn derive_aead_key_nonce(mk: &[u8; 32]) -> Result<([u8; 32], [u8; 12]), CryptoError> {
    let hk = Hkdf::<Sha256>::new(Some(&[0u8; 32]), mk);
    let mut okm = [0u8; 44];
    hk.expand(b"LANWECHAT_DR_MSG_V1", &mut okm)
        .map_err(|_| CryptoError::InvalidKeyLength)?;
    let mut key = [0u8; 32];
    let mut nonce = [0u8; 12];
    key.copy_from_slice(&okm[..32]);
    nonce.copy_from_slice(&okm[32..44]);
    okm.zeroize();
    Ok((key, nonce))
}

fn build_aad(ad: &[u8], dh_pub: &[u8; 32], pn: u32, n: u32, extra_aad: &[u8]) -> Vec<u8> {
    let mut out = Vec::with_capacity(ad.len() + 32 + 8 + extra_aad.len());
    out.extend_from_slice(ad);
    out.extend_from_slice(dh_pub);
    out.extend_from_slice(&pn.to_be_bytes());
    out.extend_from_slice(&n.to_be_bytes());
    out.extend_from_slice(extra_aad);
    out
}

impl DoubleRatchetSession {
    pub fn init_alice(root_key: [u8; 32], bob_dh_pub: [u8; 32], ad: Vec<u8>) -> Result<Self, CryptoError> {
        let dh_s = X25519StaticSecret::random_from_rng(OsRng);
        let dh_s_pub = X25519PublicKey::from(&dh_s).to_bytes();
        let bob_pk = X25519PublicKey::from(bob_dh_pub);
        let dh_out = dh_s.diffie_hellman(&bob_pk);
        let (rk, ck_s) = kdf_rk(&root_key, dh_out.as_bytes())?;

        Ok(Self {
            dh_s_priv: dh_s.to_bytes(),
            dh_s_pub,
            dh_r: Some(bob_dh_pub),
            rk,
            ck_s: Some(ck_s),
            ck_r: None,
            ns: 0,
            nr: 0,
            pn: 0,
            ad,
            skipped: HashMap::new(),
        })
    }

    pub fn init_bob(
        root_key: [u8; 32],
        bob_dh_secret: [u8; 32],
        bob_dh_pub: [u8; 32],
        ad: Vec<u8>,
    ) -> Self {
        Self {
            dh_s_priv: bob_dh_secret,
            dh_s_pub: bob_dh_pub,
            dh_r: None,
            rk: root_key,
            ck_s: None,
            ck_r: None,
            ns: 0,
            nr: 0,
            pn: 0,
            ad,
            skipped: HashMap::new(),
        }
    }

    pub fn encrypt(
        &mut self,
        plaintext: &[u8],
        extra_aad: &[u8],
    ) -> Result<RatchetCipherMessage, CryptoError> {
        let ck_s = self.ck_s.ok_or(CryptoError::InvalidKeyLength)?;
        let (next_ck, mut mk) = kdf_ck(&ck_s);
        self.ck_s = Some(next_ck);

        let n = self.ns;
        self.ns += 1;

        let (mut aead_key, mut nonce) = derive_aead_key_nonce(&mk)?;
        mk.zeroize();

        let aad = build_aad(&self.ad, &self.dh_s_pub, self.pn, n, extra_aad);
        let cipher =
            ChaCha20Poly1305::new_from_slice(&aead_key).map_err(|_| CryptoError::InvalidKeyLength)?;
        let ct = cipher
            .encrypt(
                Nonce::from_slice(&nonce),
                Payload {
                    msg: plaintext,
                    aad: &aad,
                },
            )
            .map_err(|_| CryptoError::DecryptionFailed)?;

        aead_key.zeroize();
        nonce.zeroize();

        Ok(RatchetCipherMessage {
            dh_pub: self.dh_s_pub,
            pn: self.pn,
            n,
            ciphertext: ct,
        })
    }

    pub fn decrypt(
        &mut self,
        msg: &RatchetCipherMessage,
        extra_aad: &[u8],
    ) -> Result<Vec<u8>, CryptoError> {
        // 1. Check skipped message keys first (out-of-order delivery)
        if let Some(mut entry) = self.skipped.remove(&(msg.dh_pub, msg.n)) {
            let res = Self::decrypt_with_mk(&self.ad, msg, &entry.msg_key, extra_aad);
            entry.zeroize();
            return res;
        }

        // 2. If DH ratchet key changed, advance DH ratchet
        if self.dh_r != Some(msg.dh_pub) {
            self.skip_message_keys(msg.pn)?;
            self.dh_ratchet(msg.dh_pub)?;
        }

        // 3. Skip any missing messages in current receiving chain
        self.skip_message_keys(msg.n)?;

        let ck_r = self.ck_r.ok_or(CryptoError::DecryptionFailed)?;
        let (next_ck, mut mk) = kdf_ck(&ck_r);
        self.ck_r = Some(next_ck);
        self.nr += 1;

        let res = Self::decrypt_with_mk(&self.ad, msg, &mk, extra_aad);
        mk.zeroize();
        res
    }

    fn decrypt_with_mk(
        ad: &[u8],
        msg: &RatchetCipherMessage,
        mk: &[u8; 32],
        extra_aad: &[u8],
    ) -> Result<Vec<u8>, CryptoError> {
        let (mut aead_key, mut nonce) = derive_aead_key_nonce(mk)?;
        let aad = build_aad(ad, &msg.dh_pub, msg.pn, msg.n, extra_aad);
        let cipher =
            ChaCha20Poly1305::new_from_slice(&aead_key).map_err(|_| CryptoError::InvalidKeyLength)?;
        let pt = cipher
            .decrypt(
                Nonce::from_slice(&nonce),
                Payload {
                    msg: &msg.ciphertext,
                    aad: &aad,
                },
            )
            .map_err(|_| CryptoError::DecryptionFailed)?;
        aead_key.zeroize();
        nonce.zeroize();
        Ok(pt)
    }

    fn skip_message_keys(&mut self, until: u32) -> Result<(), CryptoError> {
        if self.nr > until {
            return Err(CryptoError::DecryptionFailed); // Replay or invalid counter
        }
        if until - self.nr > MAX_SKIP || self.skipped.len() as u32 + (until - self.nr) > MAX_SKIP {
            return Err(CryptoError::MaxSkippedKeysExceeded);
        }
        if let Some(mut ck_r) = self.ck_r {
            let dh_r = self.dh_r.ok_or(CryptoError::DecryptionFailed)?;
            let ts = now_secs();
            while self.nr < until {
                let (next_ck, mk) = kdf_ck(&ck_r);
                ck_r = next_ck;
                self.skipped.insert(
                    (dh_r, self.nr),
                    SkippedKeyEntry {
                        msg_key: mk,
                        stored_at_secs: ts,
                    },
                );
                self.nr += 1;
            }
            self.ck_r = Some(ck_r);
        }
        Ok(())
    }

    fn dh_ratchet(&mut self, remote_dh_pub: [u8; 32]) -> Result<(), CryptoError> {
        self.pn = self.ns;
        self.ns = 0;
        self.nr = 0;
        self.dh_r = Some(remote_dh_pub);

        let remote_pk = X25519PublicKey::from(remote_dh_pub);
        let our_s = X25519StaticSecret::from(self.dh_s_priv);
        let dh1 = our_s.diffie_hellman(&remote_pk);
        let (rk1, ck_r) = kdf_rk(&self.rk, dh1.as_bytes())?;
        self.rk = rk1;
        self.ck_r = Some(ck_r);

        let new_dh = X25519StaticSecret::random_from_rng(OsRng);
        self.dh_s_priv = new_dh.to_bytes();
        self.dh_s_pub = X25519PublicKey::from(&new_dh).to_bytes();

        let dh2 = new_dh.diffie_hellman(&remote_pk);
        let (rk2, ck_s) = kdf_rk(&self.rk, dh2.as_bytes())?;
        self.rk = rk2;
        self.ck_s = Some(ck_s);
        Ok(())
    }

    pub fn prune_skipped_keys(&mut self, max_age_secs: u64) {
        let cutoff = now_secs().saturating_sub(max_age_secs);
        self.skipped.retain(|_, v| v.stored_at_secs >= cutoff);
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::identity::{IdentityKeyPair, OneTimePreKey, PreKeyBundle, SignedPreKey};
    use crate::x3dh::{x3dh_initiate, x3dh_respond};

    fn setup_pair() -> (DoubleRatchetSession, DoubleRatchetSession) {
        let alice_id = IdentityKeyPair::generate();
        let bob_id = IdentityKeyPair::generate();
        let bob_spk = SignedPreKey::generate(1, &bob_id);
        let bob_opk = OneTimePreKey::generate(1);
        let bundle = PreKeyBundle {
            ik_sign_pub: bob_id.sign_public,
            ik_dh_pub: bob_id.dh_public,
            identity_binding_sig: bob_id.binding_signature.clone(),
            spk_id: bob_spk.spk_id,
            spk_pub: bob_spk.public,
            spk_sig: bob_spk.signature.clone(),
            opk: Some((bob_opk.opk_id, bob_opk.public)),
        };
        let init = x3dh_initiate(&alice_id, &bundle).unwrap();
        let (bob_rk, bob_ad) = x3dh_respond(
            &bob_id,
            &bob_spk,
            Some(&bob_opk),
            &alice_id.dh_public,
            &init.ephemeral_pub,
        )
        .unwrap();

        let alice = DoubleRatchetSession::init_alice(init.root_key, bob_spk.public, init.associated_data).unwrap();
        let bob = DoubleRatchetSession::init_bob(bob_rk, bob_spk.secret, bob_spk.public, bob_ad);
        (alice, bob)
    }

    #[test]
    fn ping_pong_and_out_of_order_and_replay_protection() {
        let (mut alice, mut bob) = setup_pair();

        // Alice sends 5 messages out of order
        let m1 = alice.encrypt(b"msg-1", b"ctx").unwrap();
        let m2 = alice.encrypt(b"msg-2", b"ctx").unwrap();
        let m3 = alice.encrypt(b"msg-3", b"ctx").unwrap();
        let m4 = alice.encrypt(b"msg-4", b"ctx").unwrap();
        let m5 = alice.encrypt(b"msg-5", b"ctx").unwrap();

        // Bob receives #5 first, then #1..#4
        assert_eq!(bob.decrypt(&m5, b"ctx").unwrap(), b"msg-5");
        assert_eq!(bob.decrypt(&m3, b"ctx").unwrap(), b"msg-3");
        assert_eq!(bob.decrypt(&m1, b"ctx").unwrap(), b"msg-1");
        assert_eq!(bob.decrypt(&m4, b"ctx").unwrap(), b"msg-4");
        assert_eq!(bob.decrypt(&m2, b"ctx").unwrap(), b"msg-2");

        // Replay of #3 must fail
        assert!(bob.decrypt(&m3, b"ctx").is_err());

        // Bob replies (triggers DH ratchet)
        let r1 = bob.encrypt(b"reply-1", b"ctx").unwrap();
        assert_eq!(alice.decrypt(&r1, b"ctx").unwrap(), b"reply-1");
    }

    #[test]
    fn rejects_excessive_skip() {
        let (mut alice, mut bob) = setup_pair();
        let mut fake = alice.encrypt(b"hi", b"").unwrap();
        fake.n = MAX_SKIP + 10;
        assert!(matches!(
            bob.decrypt(&fake, b""),
            Err(CryptoError::MaxSkippedKeysExceeded)
        ));
    }
}
