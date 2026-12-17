//! Local vault-key protection.
//!
//! - Windows: DPAPI (`CryptProtectData`) under the current user profile.
//! - Linux: `0600` key file under `$XDG_DATA_HOME/lanwechat` (or the configured data dir).
//! - Optional passphrase mode (`LANWECHAT_VAULT_PASSPHRASE`) derives the key with
//!   PBKDF2-HMAC-SHA256 and stores only a random salt on disk.

use std::io::Write;
use std::path::Path;

use anyhow::Context;
use hmac::{Hmac, Mac};
use rand::rngs::OsRng;
use rand::RngCore;
use sha2::Sha256;
use zeroize::{Zeroize, ZeroizeOnDrop};

const MAGIC_DPAPI: &[u8; 4] = b"WXV1";
const MAGIC_PASSPHRASE: &[u8; 4] = b"WXVP";
const MAGIC_PLAIN: &[u8; 4] = b"WXVR";
const PBKDF2_ROUNDS: u32 = 200_000;
const ENTROPY: &[u8] = b"LanWeChat.VaultKey.v1";

#[derive(Clone, Zeroize, ZeroizeOnDrop)]
pub struct VaultKey([u8; 32]);

impl VaultKey {
    pub fn from_bytes(b: [u8; 32]) -> Self {
        Self(b)
    }

    pub fn random() -> Self {
        let mut b = [0u8; 32];
        OsRng.fill_bytes(&mut b);
        Self(b)
    }

    pub fn as_bytes(&self) -> &[u8; 32] {
        &self.0
    }

    pub fn hex(&self) -> String {
        hex::encode(self.0)
    }
}

pub fn load_or_create_vault_key(data_dir: &Path) -> anyhow::Result<VaultKey> {
    std::fs::create_dir_all(data_dir)?;
    let path = data_dir.join("vault.key");
    let passphrase = std::env::var("LANWECHAT_VAULT_PASSPHRASE").ok();

    if path.exists() {
        let raw = std::fs::read(&path).context("read vault.key")?;
        if raw.len() < 4 {
            anyhow::bail!("vault.key is corrupted");
        }
        match &raw[..4] {
            m if m == MAGIC_PASSPHRASE => {
                let pass = passphrase.ok_or_else(|| {
                    anyhow::anyhow!(
                        "VAULT_PASSPHRASE_REQUIRED: this profile is protected by a local passphrase"
                    )
                })?;
                let salt = &raw[4..];
                let key = derive_passphrase_key(pass.as_bytes(), salt)?;
                Ok(VaultKey(key))
            }
            m if m == MAGIC_DPAPI => unprotect_dpapi(&raw[4..]).map(VaultKey),
            m if m == MAGIC_PLAIN => {
                let mut key = [0u8; 32];
                if raw.len() != 4 + 32 {
                    anyhow::bail!("vault.key is corrupted");
                }
                key.copy_from_slice(&raw[4..]);
                Ok(VaultKey(key))
            }
            _ => anyhow::bail!("vault.key has unknown format"),
        }
    } else {
        if let Some(pass) = passphrase {
            let mut salt = [0u8; 16];
            OsRng.fill_bytes(&mut salt);
            let key = derive_passphrase_key(pass.as_bytes(), &salt)?;
            let mut out = Vec::with_capacity(4 + salt.len());
            out.extend_from_slice(MAGIC_PASSPHRASE);
            out.extend_from_slice(&salt);
            write_private(&path, &out)?;
            Ok(VaultKey(key))
        } else {
            let key = VaultKey::random();
            write_new_key(&path, &key)?;
            Ok(key)
        }
    }
}

/// Writes a restored vault key in the current platform's protected format.
/// Used only after an explicit, password-verified migration restore.
pub fn save_vault_key_file(path: &Path, key: &VaultKey) -> anyhow::Result<()> {
    write_new_key(path, key)
}

#[cfg(windows)]
fn write_new_key(path: &Path, key: &VaultKey) -> anyhow::Result<()> {
    let protected = protect_dpapi(&key.0)?;
    let mut out = Vec::with_capacity(4 + protected.len());
    out.extend_from_slice(MAGIC_DPAPI);
    out.extend_from_slice(&protected);
    write_private(path, &out)
}

#[cfg(not(windows))]
fn write_new_key(path: &Path, key: &VaultKey) -> anyhow::Result<()> {
    // Linux/Unix: OS file permissions (0600) protect the random vault key.
    let mut out = Vec::with_capacity(4 + 32);
    out.extend_from_slice(MAGIC_PLAIN);
    out.extend_from_slice(&key.0);
    write_private(path, &out)
}

fn write_private(path: &Path, bytes: &[u8]) -> anyhow::Result<()> {
    if let Some(parent) = path.parent() {
        std::fs::create_dir_all(parent)?;
    }
    let tmp = path.with_extension("tmp");
    {
        let mut f = std::fs::File::create(&tmp)?;
        f.write_all(bytes)?;
        f.sync_all()?;
    }
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(&tmp, std::fs::Permissions::from_mode(0o600))?;
    }
    std::fs::rename(&tmp, path)?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        let _ = std::fs::set_permissions(path, std::fs::Permissions::from_mode(0o600));
    }
    Ok(())
}

fn derive_passphrase_key(passphrase: &[u8], salt: &[u8]) -> anyhow::Result<[u8; 32]> {
    type HmacSha256 = Hmac<Sha256>;

    let mut u = {
        let mut mac = <HmacSha256 as Mac>::new_from_slice(passphrase)
            .map_err(|_| anyhow::anyhow!("invalid passphrase"))?;
        mac.update(salt);
        mac.update(&1u32.to_be_bytes());
        let res = mac.finalize().into_bytes();
        let mut arr = [0u8; 32];
        arr.copy_from_slice(&res);
        arr
    };
    let mut out = u;
    for _ in 1..PBKDF2_ROUNDS {
        let mut mac = <HmacSha256 as Mac>::new_from_slice(passphrase)
            .map_err(|_| anyhow::anyhow!("invalid passphrase"))?;
        mac.update(&u);
        let res = mac.finalize().into_bytes();
        u.copy_from_slice(&res);
        for (o, b) in out.iter_mut().zip(u.iter()) {
            *o ^= *b;
        }
    }
    Ok(out)
}

#[cfg(windows)]
fn protect_dpapi(secret: &[u8]) -> anyhow::Result<Vec<u8>> {
    use windows_sys::Win32::Foundation::LocalFree;
    use windows_sys::Win32::Security::Cryptography::{
        CryptProtectData, CRYPTPROTECT_UI_FORBIDDEN, CRYPT_INTEGER_BLOB,
    };

    let mut entropy = ENTROPY.to_vec();
    let mut in_blob = CRYPT_INTEGER_BLOB {
        cbData: secret.len() as u32,
        pbData: secret.as_ptr() as *mut u8,
    };
    let mut entropy_blob = CRYPT_INTEGER_BLOB {
        cbData: entropy.len() as u32,
        pbData: entropy.as_mut_ptr(),
    };
    let mut out_blob = CRYPT_INTEGER_BLOB {
        cbData: 0,
        pbData: std::ptr::null_mut(),
    };
    let ok = unsafe {
        CryptProtectData(
            &in_blob,
            std::ptr::null(),
            &entropy_blob,
            std::ptr::null(),
            std::ptr::null(),
            CRYPTPROTECT_UI_FORBIDDEN,
            &mut out_blob,
        )
    };
    if ok == 0 {
        anyhow::bail!("DPAPI CryptProtectData failed");
    }
    let out = unsafe {
        std::slice::from_raw_parts(out_blob.pbData, out_blob.cbData as usize).to_vec()
    };
    unsafe {
        LocalFree(out_blob.pbData as *mut core::ffi::c_void);
    }
    Ok(out)
}

#[cfg(windows)]
fn unprotect_dpapi(blob: &[u8]) -> anyhow::Result<[u8; 32]> {
    use windows_sys::Win32::Foundation::LocalFree;
    use windows_sys::Win32::Security::Cryptography::{
        CryptUnprotectData, CRYPTPROTECT_UI_FORBIDDEN, CRYPT_INTEGER_BLOB,
    };

    let mut entropy = ENTROPY.to_vec();
    let mut in_blob = CRYPT_INTEGER_BLOB {
        cbData: blob.len() as u32,
        pbData: blob.as_ptr() as *mut u8,
    };
    let mut entropy_blob = CRYPT_INTEGER_BLOB {
        cbData: entropy.len() as u32,
        pbData: entropy.as_mut_ptr(),
    };
    let mut out_blob = CRYPT_INTEGER_BLOB {
        cbData: 0,
        pbData: std::ptr::null_mut(),
    };
    let ok = unsafe {
        CryptUnprotectData(
            &in_blob,
            std::ptr::null_mut(),
            &entropy_blob,
            std::ptr::null(),
            std::ptr::null(),
            CRYPTPROTECT_UI_FORBIDDEN,
            &mut out_blob,
        )
    };
    if ok == 0 {
        anyhow::bail!("DPAPI CryptUnprotectData failed (profile moved to another Windows user?)");
    }
    let out = unsafe {
        std::slice::from_raw_parts(out_blob.pbData, out_blob.cbData as usize).to_vec()
    };
    unsafe {
        LocalFree(out_blob.pbData as *mut core::ffi::c_void);
    }
    if out.len() != 32 {
        anyhow::bail!("vault key has unexpected length");
    }
    let mut key = [0u8; 32];
    key.copy_from_slice(&out);
    Ok(key)
}

#[cfg(not(windows))]
fn unprotect_dpapi(_blob: &[u8]) -> anyhow::Result<[u8; 32]> {
    anyhow::bail!("DPAPI vault key is only readable on Windows")
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Mutex;

    static ENV_LOCK: Mutex<()> = Mutex::new(());

    #[test]
    fn passphrase_roundtrip() {
        let _guard = ENV_LOCK.lock().unwrap();
        let dir = tempfile::tempdir().unwrap();
        std::env::set_var("LANWECHAT_VAULT_PASSPHRASE", "correct horse battery staple");
        let a = load_or_create_vault_key(dir.path()).unwrap();
        let b = load_or_create_vault_key(dir.path()).unwrap();
        assert_eq!(a.hex(), b.hex());
        std::env::remove_var("LANWECHAT_VAULT_PASSPHRASE");
        assert!(load_or_create_vault_key(dir.path()).is_err());
    }

    #[cfg(windows)]
    #[test]
    fn dpapi_roundtrip() {
        let _guard = ENV_LOCK.lock().unwrap();
        let dir = tempfile::tempdir().unwrap();
        std::env::remove_var("LANWECHAT_VAULT_PASSPHRASE");
        let a = load_or_create_vault_key(dir.path()).unwrap();
        let b = load_or_create_vault_key(dir.path()).unwrap();
        assert_eq!(a.hex(), b.hex());
    }
}
