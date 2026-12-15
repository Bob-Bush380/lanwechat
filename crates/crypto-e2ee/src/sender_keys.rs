use std::collections::HashMap;

use chacha20poly1305::aead::{Aead, KeyInit, Payload};
use chacha20poly1305::{ChaCha20Poly1305, Nonce};
use ed25519_dalek::{Signature, Signer, SigningKey, Verifier, VerifyingKey};
use hkdf::Hkdf;
use hmac::{Hmac, Mac};
use rand::rngs::OsRng;
use rand::RngCore;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use zeroize::{Zeroize, ZeroizeOnDrop};

use crate::CryptoError;

const MAX_GROUP_SKIP: u32 = 2000;

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub enum GroupRole {
    Owner,
    Admin,
    Member,
}

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct GroupMemberEntry {
    pub user_id: String,
    pub ik_sign_pub: [u8; 32],
    pub role: GroupRole,
}

/// Signed Group Membership Epoch (Anti-Equivocation against compromised relay server).
#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct GroupState {
    pub group_id: String,
    pub epoch: u64,
    pub name: String,
    #[serde(default)]
    pub announcement: String,
    pub members: Vec<GroupMemberEntry>,
    pub prev_state_hash: [u8; 32],
    pub signer_id: String,
    pub signature: Vec<u8>,
}

impl GroupState {
    pub fn canonical_body_bytes(&self) -> Vec<u8> {
        let mut sorted_members = self.members.clone();
        sorted_members.sort_by(|a, b| a.user_id.cmp(&b.user_id));

        let mut h = Sha256::new();
        h.update(b"LANWECHAT_GROUP_STATE_V2");
        h.update(self.group_id.as_bytes());
        h.update(&self.epoch.to_be_bytes());
        h.update(self.name.as_bytes());
        h.update(self.announcement.as_bytes());
        h.update(&self.prev_state_hash);
        h.update(self.signer_id.as_bytes());
        for m in &sorted_members {
            h.update(m.user_id.as_bytes());
            h.update(&m.ik_sign_pub);
            h.update(&[match m.role {
                GroupRole::Owner => 2,
                GroupRole::Admin => 1,
                GroupRole::Member => 0,
            }]);
        }
        h.finalize().to_vec()
    }

    pub fn state_hash(&self) -> [u8; 32] {
        let mut h = Sha256::new();
        h.update(self.canonical_body_bytes());
        h.update(&self.signature);
        h.finalize().into()
    }

    pub fn sign_in_place(&mut self, signer_sign_secret: &[u8; 32]) {
        let sk = SigningKey::from_bytes(signer_sign_secret);
        let body = self.canonical_body_bytes();
        self.signature = sk.sign(&body).to_bytes().to_vec();
    }

    pub fn verify_transition(prev: Option<&GroupState>, next: &GroupState) -> Result<(), CryptoError> {
        let signer_pub = match prev {
            None => {
                if next.epoch != 1 || next.prev_state_hash != [0u8; 32] {
                    return Err(CryptoError::InvalidGroupEpoch);
                }
                next.members
                    .iter()
                    .find(|m| m.user_id == next.signer_id && matches!(m.role, GroupRole::Owner))
                    .map(|m| m.ik_sign_pub)
                    .ok_or(CryptoError::InvalidSignature)?
            }
            Some(p) => {
                if p.group_id != next.group_id
                    || next.epoch != p.epoch + 1
                    || next.prev_state_hash != p.state_hash()
                {
                    return Err(CryptoError::InvalidGroupEpoch);
                }
                p.members
                    .iter()
                    .find(|m| {
                        m.user_id == next.signer_id
                            && matches!(m.role, GroupRole::Owner | GroupRole::Admin)
                    })
                    .map(|m| m.ik_sign_pub)
                    .ok_or(CryptoError::InvalidSignature)?
            }
        };

        let vk = VerifyingKey::from_bytes(&signer_pub).map_err(|_| CryptoError::InvalidSignature)?;
        let sig = Signature::from_slice(&next.signature).map_err(|_| CryptoError::InvalidSignature)?;
        vk.verify(&next.canonical_body_bytes(), &sig)
            .map_err(|_| CryptoError::InvalidSignature)
    }

    /// Verifies a self-contained snapshot received through an authenticated 1:1
    /// E2EE channel (e.g. group invite). The signature must belong to an
    /// owner/admin listed in the snapshot itself.
    pub fn verify_snapshot(&self) -> Result<(), CryptoError> {
        let signer_pub = self
            .members
            .iter()
            .find(|m| {
                m.user_id == self.signer_id
                    && matches!(m.role, GroupRole::Owner | GroupRole::Admin)
            })
            .map(|m| m.ik_sign_pub)
            .ok_or(CryptoError::InvalidSignature)?;
        let vk = VerifyingKey::from_bytes(&signer_pub).map_err(|_| CryptoError::InvalidSignature)?;
        let sig =
            Signature::from_slice(&self.signature).map_err(|_| CryptoError::InvalidSignature)?;
        vk.verify(&self.canonical_body_bytes(), &sig)
            .map_err(|_| CryptoError::InvalidSignature)
    }
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct SenderKeyDistributionMessage {
    pub group_id: String,
    pub epoch: u64,
    pub chain_id: u32,
    pub iteration: u32,
    pub chain_key: [u8; 32],
    pub signing_pub: [u8; 32],
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct GroupCipherMessage {
    pub group_id: String,
    pub epoch: u64,
    pub chain_id: u32,
    pub iteration: u32,
    pub ciphertext: Vec<u8>,
    pub signature: Vec<u8>,
}

#[derive(Clone, Serialize, Deserialize, Zeroize, ZeroizeOnDrop)]
pub struct SenderKeyState {
    pub group_id: String,
    pub epoch: u64,
    pub chain_id: u32,
    pub iteration: u32,
    pub chain_key: [u8; 32],
    pub signing_secret: [u8; 32],
    pub signing_pub: [u8; 32],
    /// Initial chain state for this epoch so a receiver that missed the
    /// distribution can be re-sent the epoch root and still decrypt earlier
    /// (stashed/replayed) messages. `[0; 32]` means legacy state: fall back to
    /// the current chain key.
    #[serde(default)]
    initial_chain_key: [u8; 32],
    #[serde(default)]
    initial_iteration: u32,
}

#[derive(Clone, Serialize, Deserialize)]
pub struct SenderKeyRecord {
    pub group_id: String,
    pub epoch: u64,
    pub sender_id: String,
    pub chain_id: u32,
    pub iteration: u32,
    pub chain_key: [u8; 32],
    pub signing_pub: [u8; 32],
    pub skipped: HashMap<u32, [u8; 32]>,
}

impl Zeroize for SenderKeyRecord {
    fn zeroize(&mut self) {
        self.chain_key.zeroize();
        for (_, v) in self.skipped.iter_mut() {
            v.zeroize();
        }
    }
}

impl Drop for SenderKeyRecord {
    fn drop(&mut self) {
        self.zeroize();
    }
}

fn sender_kdf(ck: &[u8; 32]) -> ([u8; 32], [u8; 32]) {
    type HmacSha256 = Hmac<Sha256>;
    let mut mac_mk = <HmacSha256 as Mac>::new_from_slice(ck).expect("hmac key");
    mac_mk.update(&[0x01]);
    let mk_b = mac_mk.finalize().into_bytes();

    let mut mac_ck = <HmacSha256 as Mac>::new_from_slice(ck).expect("hmac key");
    mac_ck.update(&[0x02]);
    let ck_b = mac_ck.finalize().into_bytes();

    let mut mk = [0u8; 32];
    let mut next_ck = [0u8; 32];
    mk.copy_from_slice(&mk_b);
    next_ck.copy_from_slice(&ck_b);
    (next_ck, mk)
}

fn sender_aead_key_nonce(mk: &[u8; 32]) -> Result<([u8; 32], [u8; 12]), CryptoError> {
    let hk = Hkdf::<Sha256>::new(Some(&[0u8; 32]), mk);
    let mut okm = [0u8; 44];
    hk.expand(b"LANWECHAT_SK_MSG_V1", &mut okm)
        .map_err(|_| CryptoError::InvalidKeyLength)?;
    let mut k = [0u8; 32];
    let mut n = [0u8; 12];
    k.copy_from_slice(&okm[..32]);
    n.copy_from_slice(&okm[32..44]);
    okm.zeroize();
    Ok((k, n))
}

fn group_aad(group_id: &str, epoch: u64, chain_id: u32, iteration: u32) -> Vec<u8> {
    let mut aad = Vec::with_capacity(group_id.len() + 16);
    aad.extend_from_slice(group_id.as_bytes());
    aad.extend_from_slice(&epoch.to_be_bytes());
    aad.extend_from_slice(&chain_id.to_be_bytes());
    aad.extend_from_slice(&iteration.to_be_bytes());
    aad
}

impl SenderKeyState {
    pub fn generate(group_id: String, epoch: u64) -> Self {
        let mut chain_key = [0u8; 32];
        OsRng.fill_bytes(&mut chain_key);
        let chain_id = OsRng.next_u32();
        let sk = SigningKey::generate(&mut OsRng);
        let signing_pub = sk.verifying_key().to_bytes();

        Self {
            group_id,
            epoch,
            chain_id,
            iteration: 0,
            chain_key,
            signing_secret: sk.to_bytes(),
            signing_pub,
            initial_chain_key: chain_key,
            initial_iteration: 0,
        }
    }

    pub fn distribution_message(&self) -> SenderKeyDistributionMessage {
        SenderKeyDistributionMessage {
            group_id: self.group_id.clone(),
            epoch: self.epoch,
            chain_id: self.chain_id,
            iteration: self.iteration,
            chain_key: self.chain_key,
            signing_pub: self.signing_pub,
        }
    }

    /// Distribution rooted at the very start of this epoch's Sender Key chain.
    /// Used when a peer requests the key again: sending the current (advanced)
    /// chain key would make earlier in-flight messages undecryptable.
    pub fn initial_distribution_message(&self) -> SenderKeyDistributionMessage {
        let has_initial = self.initial_chain_key != [0u8; 32];
        SenderKeyDistributionMessage {
            group_id: self.group_id.clone(),
            epoch: self.epoch,
            chain_id: self.chain_id,
            iteration: if has_initial {
                self.initial_iteration
            } else {
                self.iteration
            },
            chain_key: if has_initial {
                self.initial_chain_key
            } else {
                self.chain_key
            },
            signing_pub: self.signing_pub,
        }
    }

    pub fn encrypt(&mut self, plaintext: &[u8]) -> Result<GroupCipherMessage, CryptoError> {
        let iter = self.iteration;
        let (next_ck, mut mk) = sender_kdf(&self.chain_key);
        self.chain_key = next_ck;
        self.iteration += 1;

        let (mut key, mut nonce) = sender_aead_key_nonce(&mk)?;
        mk.zeroize();

        let aad = group_aad(&self.group_id, self.epoch, self.chain_id, iter);
        let cipher =
            ChaCha20Poly1305::new_from_slice(&key).map_err(|_| CryptoError::InvalidKeyLength)?;
        let ct = cipher
            .encrypt(
                Nonce::from_slice(&nonce),
                Payload {
                    msg: plaintext,
                    aad: &aad,
                },
            )
            .map_err(|_| CryptoError::DecryptionFailed)?;
        key.zeroize();
        nonce.zeroize();

        let sk = SigningKey::from_bytes(&self.signing_secret);
        let mut sig_input = aad;
        sig_input.extend_from_slice(&ct);
        let sig = sk.sign(&sig_input).to_bytes().to_vec();

        Ok(GroupCipherMessage {
            group_id: self.group_id.clone(),
            epoch: self.epoch,
            chain_id: self.chain_id,
            iteration: iter,
            ciphertext: ct,
            signature: sig,
        })
    }
}

impl SenderKeyRecord {
    pub fn from_distribution(sender_id: String, msg: SenderKeyDistributionMessage) -> Self {
        Self {
            group_id: msg.group_id,
            epoch: msg.epoch,
            sender_id,
            chain_id: msg.chain_id,
            iteration: msg.iteration,
            chain_key: msg.chain_key,
            signing_pub: msg.signing_pub,
            skipped: HashMap::new(),
        }
    }

    pub fn decrypt(&mut self, msg: &GroupCipherMessage) -> Result<Vec<u8>, CryptoError> {
        if msg.group_id != self.group_id || msg.epoch != self.epoch || msg.chain_id != self.chain_id {
            return Err(CryptoError::InvalidGroupEpoch);
        }

        // Verify Ed25519 sender signature over AAD || ciphertext
        let aad = group_aad(&msg.group_id, msg.epoch, msg.chain_id, msg.iteration);
        let mut sig_input = aad.clone();
        sig_input.extend_from_slice(&msg.ciphertext);
        let vk = VerifyingKey::from_bytes(&self.signing_pub).map_err(|_| CryptoError::InvalidSignature)?;
        let sig = Signature::from_slice(&msg.signature).map_err(|_| CryptoError::InvalidSignature)?;
        vk.verify(&sig_input, &sig)
            .map_err(|_| CryptoError::InvalidSignature)?;

        if let Some(mut mk) = self.skipped.remove(&msg.iteration) {
            let pt = Self::decrypt_with_mk(&aad, &msg.ciphertext, &mk);
            mk.zeroize();
            return pt;
        }

        if msg.iteration < self.iteration {
            return Err(CryptoError::DecryptionFailed); // Replay
        }
        if msg.iteration - self.iteration > MAX_GROUP_SKIP {
            return Err(CryptoError::MaxSkippedKeysExceeded);
        }

        while self.iteration < msg.iteration {
            let (next_ck, mk) = sender_kdf(&self.chain_key);
            self.chain_key = next_ck;
            self.skipped.insert(self.iteration, mk);
            self.iteration += 1;
        }

        let (next_ck, mut mk) = sender_kdf(&self.chain_key);
        self.chain_key = next_ck;
        self.iteration += 1;

        let pt = Self::decrypt_with_mk(&aad, &msg.ciphertext, &mk);
        mk.zeroize();
        pt
    }

    fn decrypt_with_mk(aad: &[u8], ct: &[u8], mk: &[u8; 32]) -> Result<Vec<u8>, CryptoError> {
        let (mut key, mut nonce) = sender_aead_key_nonce(mk)?;
        let cipher =
            ChaCha20Poly1305::new_from_slice(&key).map_err(|_| CryptoError::InvalidKeyLength)?;
        let pt = cipher
            .decrypt(Nonce::from_slice(&nonce), Payload { msg: ct, aad })
            .map_err(|_| CryptoError::DecryptionFailed)?;
        key.zeroize();
        nonce.zeroize();
        Ok(pt)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::identity::IdentityKeyPair;

    #[test]
    fn group_state_prevents_unauthorized_member_injection() {
        let owner = IdentityKeyPair::generate();
        let bob = IdentityKeyPair::generate();
        let mallory = IdentityKeyPair::generate();

        let mut s1 = GroupState {
            group_id: "g1".into(),
            epoch: 1,
            name: "Dev Team".into(),
            announcement: String::new(),
            members: vec![
                GroupMemberEntry {
                    user_id: "owner".into(),
                    ik_sign_pub: owner.sign_public,
                    role: GroupRole::Owner,
                },
                GroupMemberEntry {
                    user_id: "bob".into(),
                    ik_sign_pub: bob.sign_public,
                    role: GroupRole::Member,
                },
            ],
            prev_state_hash: [0u8; 32],
            signer_id: "owner".into(),
            signature: vec![],
        };
        s1.sign_in_place(&owner.sign_secret);
        GroupState::verify_transition(None, &s1).unwrap();

        // Compromised server tries to inject Mallory signed by Mallory (not admin)
        let mut bad_s2 = GroupState {
            group_id: "g1".into(),
            epoch: 2,
            name: "Dev Team".into(),
            announcement: String::new(),
            members: vec![
                s1.members[0].clone(),
                s1.members[1].clone(),
                GroupMemberEntry {
                    user_id: "mallory".into(),
                    ik_sign_pub: mallory.sign_public,
                    role: GroupRole::Member,
                },
            ],
            prev_state_hash: s1.state_hash(),
            signer_id: "mallory".into(),
            signature: vec![],
        };
        bad_s2.sign_in_place(&mallory.sign_secret);
        assert!(GroupState::verify_transition(Some(&s1), &bad_s2).is_err());
    }

    #[test]
    fn sender_keys_and_kick_rotation_isolates_removed_member() {
        let mut alice_epoch1 = SenderKeyState::generate("g1".into(), 1);
        let mut bob_rec1 = SenderKeyRecord::from_distribution("alice".into(), alice_epoch1.distribution_message());
        let mut eve_rec1 = SenderKeyRecord::from_distribution("alice".into(), alice_epoch1.distribution_message());

        let msg1 = alice_epoch1.encrypt(b"hello group").unwrap();
        let msg2 = alice_epoch1.encrypt(b"out of order").unwrap();
        assert_eq!(bob_rec1.decrypt(&msg2).unwrap(), b"out of order");
        assert_eq!(bob_rec1.decrypt(&msg1).unwrap(), b"hello group");
        assert_eq!(eve_rec1.decrypt(&msg1).unwrap(), b"hello group");

        // Eve is kicked -> Epoch 2 rotation, new SenderKey NOT distributed to Eve
        let mut alice_epoch2 = SenderKeyState::generate("g1".into(), 2);
        let mut bob_rec2 = SenderKeyRecord::from_distribution("alice".into(), alice_epoch2.distribution_message());

        let secret_msg = alice_epoch2.encrypt(b"post-kick secret").unwrap();
        assert_eq!(bob_rec2.decrypt(&secret_msg).unwrap(), b"post-kick secret");
        assert!(eve_rec1.decrypt(&secret_msg).is_err());
    }

    #[test]
    fn initial_distribution_resend_can_decrypt_earlier_messages() {
        let mut alice = SenderKeyState::generate("g1".into(), 1);
        let msg0 = alice.encrypt(b"first").unwrap();
        let _msg1 = alice.encrypt(b"second").unwrap();
        assert_eq!(alice.iteration, 2);

        // Sender advanced; a late-joining peer requests the key and must still
        // be able to decrypt the stashed first message from the epoch root.
        let initial = alice.initial_distribution_message();
        assert_eq!(initial.iteration, 0);
        let mut late = SenderKeyRecord::from_distribution("alice".into(), initial);
        assert_eq!(late.decrypt(&msg0).unwrap(), b"first");
        assert_eq!(late.decrypt(&_msg1).unwrap(), b"second");
    }
}
