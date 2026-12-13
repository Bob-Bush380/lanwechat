use hkdf::Hkdf;
use rand::rngs::OsRng;
use sha2::Sha256;
use x25519_dalek::{PublicKey as X25519PublicKey, StaticSecret as X25519StaticSecret};
use zeroize::Zeroize;

use crate::identity::{IdentityKeyPair, OneTimePreKey, PreKeyBundle, SignedPreKey};
use crate::CryptoError;

const X3DH_INFO: &[u8] = b"LANWECHAT_X3DH_V1";

pub struct X3dhInitResult {
    pub root_key: [u8; 32],
    pub ephemeral_pub: [u8; 32],
    pub used_spk_id: u32,
    pub used_opk_id: Option<u32>,
    pub associated_data: Vec<u8>,
}

/// Initiator (Alice) performs X3DH against responder's (Bob) verified PreKeyBundle.
pub fn x3dh_initiate(
    our_identity: &IdentityKeyPair,
    their_bundle: &PreKeyBundle,
) -> Result<X3dhInitResult, CryptoError> {
    their_bundle.verify()?;

    let ek_secret = X25519StaticSecret::random_from_rng(OsRng);
    let ek_pub = X25519PublicKey::from(&ek_secret).to_bytes();

    let ik_a = our_identity.dh_static_secret();
    let ik_b = X25519PublicKey::from(their_bundle.ik_dh_pub);
    let spk_b = X25519PublicKey::from(their_bundle.spk_pub);

    let dh1 = ik_a.diffie_hellman(&spk_b);
    let dh2 = ek_secret.diffie_hellman(&ik_b);
    let dh3 = ek_secret.diffie_hellman(&spk_b);

    let mut ikm = Vec::with_capacity(32 + 32 * 4);
    ikm.extend_from_slice(&[0xFFu8; 32]); // Signal domain separator
    ikm.extend_from_slice(dh1.as_bytes());
    ikm.extend_from_slice(dh2.as_bytes());
    ikm.extend_from_slice(dh3.as_bytes());

    let used_opk_id = if let Some((opk_id, opk_pub_bytes)) = their_bundle.opk {
        let opk_b = X25519PublicKey::from(opk_pub_bytes);
        let dh4 = ek_secret.diffie_hellman(&opk_b);
        ikm.extend_from_slice(dh4.as_bytes());
        Some(opk_id)
    } else {
        None
    };

    let hk = Hkdf::<Sha256>::new(Some(&[0u8; 32]), &ikm);
    let mut root_key = [0u8; 32];
    hk.expand(X3DH_INFO, &mut root_key)
        .map_err(|_| CryptoError::InvalidKeyLength)?;
    ikm.zeroize();

    let mut associated_data = Vec::with_capacity(64);
    associated_data.extend_from_slice(&our_identity.dh_public);
    associated_data.extend_from_slice(&their_bundle.ik_dh_pub);

    Ok(X3dhInitResult {
        root_key,
        ephemeral_pub: ek_pub,
        used_spk_id: their_bundle.spk_id,
        used_opk_id,
        associated_data,
    })
}

/// Responder (Bob) derives the identical X3DH root key upon receiving Alice's initial PreKey message.
pub fn x3dh_respond(
    our_identity: &IdentityKeyPair,
    our_spk: &SignedPreKey,
    our_opk: Option<&OneTimePreKey>,
    their_ik_dh_pub: &[u8; 32],
    their_ek_pub: &[u8; 32],
) -> Result<([u8; 32], Vec<u8>), CryptoError> {
    let ik_b = our_identity.dh_static_secret();
    let spk_b = our_spk.dh_static_secret();
    let ik_a = X25519PublicKey::from(*their_ik_dh_pub);
    let ek_a = X25519PublicKey::from(*their_ek_pub);

    let dh1 = spk_b.diffie_hellman(&ik_a);
    let dh2 = ik_b.diffie_hellman(&ek_a);
    let dh3 = spk_b.diffie_hellman(&ek_a);

    let mut ikm = Vec::with_capacity(32 + 32 * 4);
    ikm.extend_from_slice(&[0xFFu8; 32]);
    ikm.extend_from_slice(dh1.as_bytes());
    ikm.extend_from_slice(dh2.as_bytes());
    ikm.extend_from_slice(dh3.as_bytes());

    if let Some(opk) = our_opk {
        let dh4 = opk.dh_static_secret().diffie_hellman(&ek_a);
        ikm.extend_from_slice(dh4.as_bytes());
    }

    let hk = Hkdf::<Sha256>::new(Some(&[0u8; 32]), &ikm);
    let mut root_key = [0u8; 32];
    hk.expand(X3DH_INFO, &mut root_key)
        .map_err(|_| CryptoError::InvalidKeyLength)?;
    ikm.zeroize();

    let mut associated_data = Vec::with_capacity(64);
    associated_data.extend_from_slice(their_ik_dh_pub);
    associated_data.extend_from_slice(&our_identity.dh_public);

    Ok((root_key, associated_data))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn x3dh_with_and_without_opk_produces_matching_root_key() {
        let alice = IdentityKeyPair::generate();
        let bob = IdentityKeyPair::generate();
        let bob_spk = SignedPreKey::generate(1, &bob);
        let bob_opk = OneTimePreKey::generate(10);

        // With OPK
        let bundle_with = PreKeyBundle {
            ik_sign_pub: bob.sign_public,
            ik_dh_pub: bob.dh_public,
            identity_binding_sig: bob.binding_signature.clone(),
            spk_id: bob_spk.spk_id,
            spk_pub: bob_spk.public,
            spk_sig: bob_spk.signature.clone(),
            opk: Some((bob_opk.opk_id, bob_opk.public)),
        };
        let init1 = x3dh_initiate(&alice, &bundle_with).unwrap();
        let (rk1, ad1) = x3dh_respond(
            &bob,
            &bob_spk,
            Some(&bob_opk),
            &alice.dh_public,
            &init1.ephemeral_pub,
        )
        .unwrap();
        assert_eq!(init1.root_key, rk1);
        assert_eq!(init1.associated_data, ad1);

        // Without OPK fallback
        let bundle_without = PreKeyBundle {
            opk: None,
            ..bundle_with
        };
        let init2 = x3dh_initiate(&alice, &bundle_without).unwrap();
        let (rk2, ad2) = x3dh_respond(
            &bob,
            &bob_spk,
            None,
            &alice.dh_public,
            &init2.ephemeral_pub,
        )
        .unwrap();
        assert_eq!(init2.root_key, rk2);
        assert_eq!(init2.associated_data, ad2);
        assert_ne!(rk1, rk2);
    }
}
