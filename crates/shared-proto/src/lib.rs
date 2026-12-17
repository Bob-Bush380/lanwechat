use bytes::{Buf, BufMut, BytesMut};
use prost::Message;
use thiserror::Error;

pub mod ipc {
    include!(concat!(env!("OUT_DIR"), "/lanwechat.ipc.rs"));
}

pub mod relay {
    include!(concat!(env!("OUT_DIR"), "/lanwechat.relay.rs"));
}

/// Maximum IPC frame size (16 MiB). Large files/images must pass local paths, never raw bytes.
pub const MAX_IPC_FRAME_BYTES: usize = 16 * 1024 * 1024;

/// Canonical byte strings signed with a user's Ed25519 identity key.
///
/// The relay and the client must build these exactly the same way, otherwise
/// signature verification fails, so they live here instead of being duplicated.
pub mod signing {
    /// Signed by the uploader when deleting a blob: `DELETE /api/v1/blobs/{id}`.
    pub fn delete_blob_payload(blob_id: &str, timestamp_ms: i64) -> String {
        format!("lanwechat.delete-blob.v1\n{blob_id}\n{timestamp_ms}")
    }

    /// Signed by the group owner when dissolving a group.
    pub fn dissolve_group_payload(group_id: &str, timestamp_ms: i64) -> String {
        format!("lanwechat.dissolve-group.v1\n{group_id}\n{timestamp_ms}")
    }

    /// Signed by the user when updating their profile: `POST /api/v1/profile`.
    pub fn update_profile_payload(
        user_id: &str,
        timestamp_ms: i64,
        display_name: &str,
        avatar: &str,
        group: &str,
    ) -> String {
        format!(
            "lanwechat.update-profile.v1\n{user_id}\n{timestamp_ms}\n{display_name}\n{avatar}\n{group}"
        )
    }

    /// Signed by the account identity key when uploading/replacing the
    /// encrypted full-migration backup: `PUT /api/v1/backup`.
    pub fn backup_put_payload(
        user_id: &str,
        timestamp_ms: i64,
        ciphertext_sha256: &str,
        overwrite: bool,
        recovery_pub_hex: &str,
    ) -> String {
        format!(
            "lanwechat.backup-put.v1\n{user_id}\n{timestamp_ms}\n{ciphertext_sha256}\n{}\n{recovery_pub_hex}",
            if overwrite { "1" } else { "0" }
        )
    }

    /// Signed by the account identity key when reading backup metadata/versions
    /// or downloading a backup while logged in: `GET /api/v1/backup*`.
    pub fn backup_get_payload(user_id: &str, timestamp_ms: i64) -> String {
        format!("lanwechat.backup-get.v1\n{user_id}\n{timestamp_ms}")
    }

    /// Signed by the backup-password-derived recovery key on a brand-new device
    /// that does not yet hold the account identity private key.
    pub fn backup_recover_payload(user_id: &str, timestamp_ms: i64) -> String {
        format!("lanwechat.backup-recover.v1\n{user_id}\n{timestamp_ms}")
    }
}
pub const IPC_PROTOCOL_VERSION: u32 = 1;

#[derive(Debug, Error)]
pub enum FrameCodecError {
    #[error("frame too large: {0} bytes (max {MAX_IPC_FRAME_BYTES})")]
    FrameTooLarge(usize),
    #[error("protobuf decode error: {0}")]
    Decode(#[from] prost::DecodeError),
    #[error("protobuf encode error: {0}")]
    Encode(#[from] prost::EncodeError),
}

/// Encode a Prost message into a 4-byte Big-Endian length-prefixed frame.
pub fn encode_length_prefixed<M: Message>(msg: &M) -> Result<Vec<u8>, FrameCodecError> {
    let body_len = msg.encoded_len();
    if body_len > MAX_IPC_FRAME_BYTES {
        return Err(FrameCodecError::FrameTooLarge(body_len));
    }
    let mut buf = Vec::with_capacity(4 + body_len);
    buf.put_u32(body_len as u32);
    msg.encode(&mut buf)?;
    Ok(buf)
}

/// Try to decode one 4-byte Big-Endian length-prefixed frame from a mutable buffer.
/// Returns `Ok(None)` when more bytes are needed.
pub fn try_decode_length_prefixed<M: Message + Default>(
    buf: &mut BytesMut,
) -> Result<Option<M>, FrameCodecError> {
    if buf.len() < 4 {
        return Ok(None);
    }
    let mut len_bytes = [0u8; 4];
    len_bytes.copy_from_slice(&buf[..4]);
    let frame_len = u32::from_be_bytes(len_bytes) as usize;
    if frame_len > MAX_IPC_FRAME_BYTES {
        return Err(FrameCodecError::FrameTooLarge(frame_len));
    }
    if buf.len() < 4 + frame_len {
        return Ok(None);
    }
    buf.advance(4);
    let body = buf.split_to(frame_len);
    let msg = M::decode(body)?;
    Ok(Some(msg))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn roundtrip_ipc_ping_packet() {
        let pkt = ipc::IpcPacket {
            request_id: 42,
            payload: Some(ipc::ipc_packet::Payload::Ping(ipc::PingRequest {
                client_timestamp_ms: 1733750000000,
                echo_payload: "hello-qt-rust".to_string(),
            })),
        };
        let encoded = encode_length_prefixed(&pkt).unwrap();
        let mut buf = BytesMut::from(&encoded[..]);
        let decoded: ipc::IpcPacket = try_decode_length_prefixed(&mut buf).unwrap().unwrap();
        assert_eq!(decoded.request_id, 42);
        match decoded.payload {
            Some(ipc::ipc_packet::Payload::Ping(p)) => {
                assert_eq!(p.echo_payload, "hello-qt-rust");
            }
            _ => panic!("unexpected payload"),
        }
    }
}
