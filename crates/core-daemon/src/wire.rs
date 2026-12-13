//! Encrypted application payloads carried inside Double Ratchet / SenderKey ciphertexts.
//! None of these structures ever appears on the relay in plaintext.

use crypto_e2ee::double_ratchet::RatchetCipherMessage;
use crypto_e2ee::sender_keys::{GroupCipherMessage, GroupState, SenderKeyDistributionMessage};
use serde::{Deserialize, Serialize};

#[derive(Serialize, Deserialize, Clone, Debug)]
pub struct PreKeyHeader {
    pub sender_ik_dh_pub: [u8; 32],
    pub ephemeral_pub: [u8; 32],
    pub spk_id: u32,
    pub opk_id: Option<u32>,
}

#[derive(Serialize, Deserialize, Clone, Debug)]
pub struct DirectWire {
    pub prekey_header: Option<PreKeyHeader>,
    pub ratchet_msg: RatchetCipherMessage,
}

#[derive(Serialize, Deserialize, Clone, Debug)]
pub struct GroupWire {
    pub sender_id: String,
    pub sender_name: String,
    pub group_id: String,
    pub epoch: u64,
    pub msg: GroupCipherMessage,
}

#[derive(Serialize, Deserialize, Clone, Debug, Default)]
pub struct AttachmentDescriptor {
    #[serde(default)]
    pub attachment_id: String,
    #[serde(default)]
    pub blob_id: String,
    #[serde(default)]
    pub file_name: String,
    #[serde(default)]
    pub file_size: u64,
    #[serde(default)]
    pub mime_type: String,
    #[serde(default)]
    pub plaintext_sha256: String,
    #[serde(default)]
    pub file_key_hex: String,
    #[serde(default)]
    pub base_nonce_hex: String,
    #[serde(default)]
    pub chunk_size: u32,
    #[serde(default)]
    pub total_chunks: u32,
    #[serde(default)]
    pub is_image: bool,
    #[serde(default)]
    pub width: u32,
    #[serde(default)]
    pub height: u32,
    #[serde(default)]
    pub thumb_blob_id: String,
    #[serde(default)]
    pub thumb_file_key_hex: String,
    #[serde(default)]
    pub thumb_base_nonce_hex: String,
    #[serde(default)]
    pub thumb_size: u64,
}

#[derive(Serialize, Deserialize, Clone, Debug, Default)]
pub struct ContentPayload {
    #[serde(default)]
    pub text: String,
    #[serde(default)]
    pub reply_to: Option<String>,
    #[serde(default)]
    pub mentions: Vec<String>,
    #[serde(default)]
    pub at_all: bool,
    #[serde(default)]
    pub attachment: Option<AttachmentDescriptor>,
    #[serde(default)]
    pub revoke: Option<String>,
    #[serde(default)]
    pub sender_key: Option<SenderKeyDistributionMessage>,
    #[serde(default)]
    pub group_state: Option<GroupState>,
    #[serde(default)]
    pub nickname: Option<String>,
    #[serde(default)]
    pub request_sender_key: Option<String>,
    #[serde(default)]
    pub leave_group: Option<String>,
    #[serde(default)]
    pub dissolve_group: Option<String>,
    #[serde(default)]
    pub sent_at_ms: i64,
}

impl ContentPayload {
    pub fn text(text: impl Into<String>) -> Self {
        Self {
            text: text.into(),
            ..Default::default()
        }
    }

    pub fn preview(&self) -> String {
        if let Some(a) = &self.attachment {
            if a.is_image {
                return "[图片]".to_string();
            }
            return format!("[文件] {}", a.file_name);
        }
        if self.revoke.is_some() {
            return "[撤回了一条消息]".to_string();
        }
        if self.sender_key.is_some() || self.group_state.is_some() {
            return String::new();
        }
        self.text.clone()
    }
}
