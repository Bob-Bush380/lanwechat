use std::sync::Arc;
use std::time::{SystemTime, UNIX_EPOCH};

use axum::body::{Body, Bytes};
use axum::extract::{DefaultBodyLimit, Path, Query, State};
use axum::http::{header, HeaderMap, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::routing::{get, post, put};
use axum::{Json, Router};
use crypto_e2ee::identity::PreKeyBundle;
use ed25519_dalek::{Signature, Verifier, VerifyingKey};
use serde::{Deserialize, Serialize};
use tokio::io::{AsyncReadExt, AsyncSeekExt, AsyncWriteExt};
use tokio_util::io::ReaderStream;
use uuid::Uuid;

use crate::config::DirectoryMode;
use crate::db::BlobRecord;
use crate::state::AppState;

#[derive(Deserialize)]
pub struct RegisterReq {
    pub user_id: String,
    pub display_name: String,
    pub ik_sign_pub_hex: String,
    pub ik_dh_pub_hex: String,
    pub identity_binding_sig_hex: String,
    pub spk_id: u32,
    pub spk_pub_hex: String,
    pub spk_sig_hex: String,
    pub opks: Vec<OpkItem>,
    #[serde(default)]
    pub avatar: String,
    #[serde(default)]
    pub group: String,
}

#[derive(Deserialize)]
pub struct OpkItem {
    pub opk_id: u32,
    pub opk_pub_hex: String,
}

#[derive(Serialize)]
pub struct RegisterResp {
    pub ok: bool,
    pub server_fingerprint: String,
}

#[derive(Serialize)]
pub struct DirectoryEntry {
    pub user_id: String,
    pub display_name: String,
    pub avatar: String,
    pub group: String,
    pub ik_sign_pub_hex: String,
}

#[derive(Deserialize)]
pub struct ProfileUpdateReq {
    pub user_id: String,
    pub display_name: String,
    #[serde(default)]
    pub avatar: String,
    #[serde(default)]
    pub group: String,
    pub timestamp_ms: i64,
    pub signature_hex: String,
}

#[derive(Deserialize)]
pub struct BlobInitReq {
    pub uploader_id: String,
    pub total_size: u64,
    pub chunk_size: u32,
    /// Optional: resume an existing upload session (断点续传).
    pub upload_id: Option<String>,
}

#[derive(Serialize)]
pub struct BlobInitResp {
    pub upload_id: String,
    pub chunk_count: u32,
    pub existing_chunks: Vec<u32>,
    pub chunk_size: u32,
}

#[derive(Serialize)]
pub struct BlobCompleteResp {
    pub blob_id: String,
    pub total_ciphertext_size: u64,
}

#[derive(Deserialize, Default)]
pub struct DirectoryQuery {
    pub q: Option<String>,
}

pub fn api_router() -> Router<Arc<AppState>> {
    Router::new()
        .route("/api/v1/health", get(health))
        .route("/api/v1/register", post(register_user))
        .route("/api/v1/profile", post(update_profile))
        .route("/api/v1/directory", get(get_directory))
        .route("/api/v1/blobs/init", post(blob_init))
        .route("/api/v1/blobs/{upload_id}/chunks/{index}", put(blob_put_chunk))
        .route("/api/v1/blobs/{upload_id}/complete", post(blob_complete))
        .route(
            "/api/v1/blobs/{blob_id}",
            get(blob_download).delete(blob_delete),
        )
        .layer(DefaultBodyLimit::max(16 * 1024 * 1024))
}

async fn health(State(st): State<Arc<AppState>>) -> impl IntoResponse {
    Json(serde_json::json!({
        "status": "ok",
        "name": st.cfg.server_name,
        "fingerprint": st.cert_fingerprint,
        "max_blob_size": st.cfg.max_blob_size,
        "blob_ttl_hours": st.cfg.blob_ttl_hours,
    }))
}

fn bad_request(msg: impl Into<String>) -> (StatusCode, String) {
    (StatusCode::BAD_REQUEST, msg.into())
}

async fn register_user(
    State(st): State<Arc<AppState>>,
    Json(req): Json<RegisterReq>,
) -> Result<Json<RegisterResp>, (StatusCode, String)> {
    let decode32 = |h: &str| -> Result<[u8; 32], (StatusCode, String)> {
        let b = hex::decode(h).map_err(|_| bad_request("invalid hex"))?;
        b.try_into()
            .map_err(|_| bad_request("expected 32-byte key"))
    };

    if req.user_id.is_empty() || req.user_id.len() > 64 {
        return Err(bad_request("invalid user_id length"));
    }

    let ik_sign = decode32(&req.ik_sign_pub_hex)?;
    let ik_dh = decode32(&req.ik_dh_pub_hex)?;
    let binding_sig =
        hex::decode(&req.identity_binding_sig_hex).map_err(|_| bad_request("invalid binding sig"))?;
    let spk_pub = decode32(&req.spk_pub_hex)?;
    let spk_sig = hex::decode(&req.spk_sig_hex).map_err(|_| bad_request("invalid spk sig"))?;

    let bundle = PreKeyBundle {
        ik_sign_pub: ik_sign,
        ik_dh_pub: ik_dh,
        identity_binding_sig: binding_sig.clone(),
        spk_id: req.spk_id,
        spk_pub,
        spk_sig: spk_sig.clone(),
        opk: None,
    };
    bundle
        .verify()
        .map_err(|_| bad_request("invalid key signatures"))?;

    let mut opks = Vec::with_capacity(req.opks.len());
    for o in req.opks {
        let p = decode32(&o.opk_pub_hex)?;
        opks.push((o.opk_id, p.to_vec()));
    }

    let profile_group = req.group.trim().to_string();
    if req.avatar.len() > 131_072 || profile_group.chars().count() > 40 {
        return Err(bad_request("invalid profile payload"));
    }

    st.db
        .upsert_user(
            &req.user_id,
            &ik_sign,
            &ik_dh,
            &binding_sig,
            req.spk_id,
            &spk_pub,
            &spk_sig,
            &req.display_name,
            &req.avatar,
            &opks,
        )
        .map_err(|e| (StatusCode::CONFLICT, e.to_string()))?;

    if !profile_group.is_empty() {
        let _ = st.db.update_user_profile(
            &req.user_id,
            &req.display_name,
            &req.avatar,
            &profile_group,
        );
    }

    let env = shared_proto::relay::ServerEnvelope {
        seq_id: 0,
        payload: Some(shared_proto::relay::server_envelope::Payload::ProfileUpdated(
            shared_proto::relay::ProfileUpdated {
                user_id: req.user_id.clone(),
                display_name: req.display_name.clone(),
                avatar: req.avatar.clone(),
                group: profile_group,
            },
        )),
    };
    let online = st.online.read().await;
    for (uid, tx) in online.iter() {
        if uid != &req.user_id {
            let _ = tx.send(env.clone()).await;
        }
    }

    Ok(Json(RegisterResp {
        ok: true,
        server_fingerprint: st.cert_fingerprint.clone(),
    }))
}

async fn update_profile(
    State(st): State<Arc<AppState>>,
    Json(req): Json<ProfileUpdateReq>,
) -> Result<StatusCode, (StatusCode, String)> {
    const WINDOW_MS: i64 = 5 * 60 * 1000;
    let display_name = req.display_name.trim().to_string();
    let profile_group = req.group.trim().to_string();
    if req.user_id.is_empty()
        || display_name.is_empty()
        || display_name.chars().count() > 64
        || req.avatar.len() > 131_072
        || profile_group.chars().count() > 40
    {
        return Err(bad_request("invalid profile payload"));
    }
    if (now_ms() - req.timestamp_ms).abs() > WINDOW_MS {
        return Err((StatusCode::UNAUTHORIZED, "timestamp out of window".into()));
    }
    let user = st
        .db
        .get_user(&req.user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::UNAUTHORIZED, "unknown user".into()))?;
    let key: [u8; 32] = user
        .ik_sign_pub
        .as_slice()
        .try_into()
        .map_err(|_| (StatusCode::UNAUTHORIZED, "corrupt stored key".into()))?;
    let vk = VerifyingKey::from_bytes(&key)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "invalid key".into()))?;
    let sig_bytes = hex::decode(&req.signature_hex)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "bad signature hex".into()))?;
    let sig = Signature::from_slice(&sig_bytes)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "bad signature".into()))?;
    let payload = shared_proto::signing::update_profile_payload(
        &req.user_id,
        req.timestamp_ms,
        &display_name,
        &req.avatar,
        &profile_group,
    );
    vk.verify(payload.as_bytes(), &sig)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "signature verification failed".into()))?;

    st.db
        .update_user_profile(&req.user_id, &display_name, &req.avatar, &profile_group)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    let env = shared_proto::relay::ServerEnvelope {
        seq_id: 0,
        payload: Some(shared_proto::relay::server_envelope::Payload::ProfileUpdated(
            shared_proto::relay::ProfileUpdated {
                user_id: req.user_id.clone(),
                display_name,
                avatar: req.avatar,
                group: profile_group,
            },
        )),
    };
    let online = st.online.read().await;
    for tx in online.values() {
        let _ = tx.send(env.clone()).await;
    }
    Ok(StatusCode::NO_CONTENT)
}

async fn get_directory(
    State(st): State<Arc<AppState>>,
    Query(q): Query<DirectoryQuery>,
) -> Result<Json<Vec<DirectoryEntry>>, StatusCode> {
    if st.cfg.directory_mode != DirectoryMode::LanVisible {
        return Err(StatusCode::FORBIDDEN);
    }
    let rows = st
        .db
        .list_directory()
        .map_err(|_| StatusCode::INTERNAL_SERVER_ERROR)?;
    let needle = q.q.unwrap_or_default().to_lowercase();
    let entries = rows
        .into_iter()
        .filter(|(user_id, display_name, _, _, group)| {
            needle.is_empty()
                || user_id.to_lowercase().contains(&needle)
                || display_name.to_lowercase().contains(&needle)
                || group.to_lowercase().contains(&needle)
        })
        .map(|(user_id, display_name, avatar, ik_sign, group)| DirectoryEntry {
            user_id,
            display_name,
            avatar,
            group,
            ik_sign_pub_hex: hex::encode(ik_sign),
        })
        .collect();
    Ok(Json(entries))
}

fn now_secs() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0)
}

fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

/// Deletes are signed with the uploader's Ed25519 identity key so a relay that
/// only trusts `uploader_id` strings cannot be tricked into wiping someone
/// else's blob. Returns the authenticated user id.
fn verify_blob_delete_auth(
    st: &AppState,
    headers: &HeaderMap,
    blob_id: &str,
) -> Result<String, (StatusCode, String)> {
    const WINDOW_MS: i64 = 5 * 60 * 1000;
    let header_str = |name: &str| -> Option<String> {
        headers
            .get(name)
            .and_then(|v| v.to_str().ok())
            .map(|s| s.trim().to_string())
    };
    let user_id = header_str("x-user-id")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-User-Id".into()))?;
    let ts: i64 = header_str("x-timestamp")
        .and_then(|s| s.parse().ok())
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Timestamp".into()))?;
    let sig_hex = header_str("x-signature")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Signature".into()))?;

    if (now_ms() - ts).abs() > WINDOW_MS {
        return Err((StatusCode::UNAUTHORIZED, "timestamp out of window".into()));
    }

    let user = st
        .db
        .get_user(&user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::UNAUTHORIZED, "unknown user".into()))?;
    let key: [u8; 32] = user
        .ik_sign_pub
        .as_slice()
        .try_into()
        .map_err(|_| (StatusCode::UNAUTHORIZED, "corrupt stored key".into()))?;
    let vk = VerifyingKey::from_bytes(&key)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "invalid key".into()))?;
    let sig_bytes =
        hex::decode(&sig_hex).map_err(|_| (StatusCode::UNAUTHORIZED, "bad signature hex".into()))?;
    let sig = Signature::from_slice(&sig_bytes)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "bad signature".into()))?;

    let payload = shared_proto::signing::delete_blob_payload(blob_id, ts);
    vk.verify(payload.as_bytes(), &sig)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "signature verification failed".into()))?;
    Ok(user_id)
}

async fn blob_delete(
    State(st): State<Arc<AppState>>,
    Path(blob_id): Path<String>,
    headers: HeaderMap,
) -> Result<StatusCode, (StatusCode, String)> {
    let user_id = verify_blob_delete_auth(&st, &headers, &blob_id)?;
    let rec = st
        .db
        .get_blob(&blob_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::NOT_FOUND, "blob not found".into()))?;
    if rec.uploader_id != user_id {
        return Err((
            StatusCode::FORBIDDEN,
            "only the uploader can delete this blob".into(),
        ));
    }
    if !rec.storage_path.is_empty() {
        let _ = tokio::fs::remove_dir_all(&rec.storage_path).await;
    }
    st.db
        .delete_blob(&blob_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    Ok(StatusCode::NO_CONTENT)
}

fn expected_chunk_len(rec: &BlobRecord, index: u32) -> u64 {
    // Each ciphertext chunk carries a 16-byte Poly1305 tag.
    const TAG: u64 = 16;
    if index + 1 < rec.chunk_count {
        rec.chunk_size as u64 + TAG
    } else {
        let consumed = (rec.chunk_count as u64 - 1) * rec.chunk_size as u64;
        rec.total_size.saturating_sub(consumed) + TAG
    }
}

fn scan_existing_chunks(dir: &std::path::Path) -> Vec<u32> {
    let mut out = Vec::new();
    if let Ok(entries) = std::fs::read_dir(dir) {
        for entry in entries.flatten() {
            let name = entry.file_name().to_string_lossy().to_string();
            if let Some(idx) = name
                .strip_prefix("chunk_")
                .and_then(|s| s.strip_suffix(".bin"))
                .and_then(|s| s.parse::<u32>().ok())
            {
                out.push(idx);
            }
        }
    }
    out.sort_unstable();
    out
}

async fn blob_init(
    State(st): State<Arc<AppState>>,
    Json(req): Json<BlobInitReq>,
) -> Result<Json<BlobInitResp>, (StatusCode, String)> {
    if req.total_size == 0 || req.total_size > st.cfg.max_blob_size || req.chunk_size == 0 {
        return Err(bad_request("invalid blob size"));
    }
    if req.chunk_size > 8 * 1024 * 1024 {
        return Err(bad_request("chunk_size too large (max 8 MiB)"));
    }

    if let Some(existing_id) = req.upload_id.as_deref() {
        if let Some(rec) = st
            .db
            .get_blob(existing_id)
            .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        {
            if rec.uploader_id != req.uploader_id
                || rec.total_size != req.total_size
                || rec.chunk_size != req.chunk_size
            {
                return Err((StatusCode::CONFLICT, "resume parameters mismatch".into()));
            }
            let dir = std::path::PathBuf::from(&rec.storage_path);
            let existing = if rec.completed && dir.join("blob.enc").is_file() {
                (0..rec.chunk_count).collect()
            } else {
                scan_existing_chunks(&dir)
                    .into_iter()
                    .filter(|&idx| {
                        std::fs::metadata(dir.join(format!("chunk_{idx:06}.bin")))
                            .map(|m| m.len() == expected_chunk_len(&rec, idx))
                            .unwrap_or(false)
                    })
                    .collect()
            };
            return Ok(Json(BlobInitResp {
                upload_id: rec.blob_id,
                chunk_count: rec.chunk_count,
                existing_chunks: existing,
                chunk_size: rec.chunk_size,
            }));
        }
        // Expired/unknown upload id: fall through and start a fresh upload.
    }

    let upload_id = Uuid::new_v4().to_string();
    let chunk_count = req
        .total_size
        .div_ceil(req.chunk_size as u64)
        .max(1) as u32;
    let blob_dir = st.blob_dir.join(&upload_id);
    std::fs::create_dir_all(&blob_dir)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    let expires_at = now_secs() + (st.cfg.blob_ttl_hours as i64) * 3600;

    st.db
        .create_blob(&BlobRecord {
            blob_id: upload_id.clone(),
            uploader_id: req.uploader_id,
            total_size: req.total_size,
            chunk_size: req.chunk_size,
            chunk_count,
            storage_path: blob_dir.to_string_lossy().into_owned(),
            completed: false,
            expires_at,
        })
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    Ok(Json(BlobInitResp {
        upload_id,
        chunk_count,
        existing_chunks: Vec::new(),
        chunk_size: req.chunk_size,
    }))
}

async fn blob_put_chunk(
    State(st): State<Arc<AppState>>,
    Path((upload_id, index)): Path<(String, u32)>,
    body: Bytes,
) -> Result<StatusCode, (StatusCode, String)> {
    let rec = st
        .db
        .get_blob(&upload_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::NOT_FOUND, "upload_id not found".into()))?;
    if rec.completed {
        return Err((StatusCode::CONFLICT, "upload already completed".into()));
    }
    if index >= rec.chunk_count {
        return Err(bad_request("chunk index out of range"));
    }
    let expected = expected_chunk_len(&rec, index);
    if body.len() as u64 != expected {
        return Err(bad_request(format!(
            "chunk {index} size mismatch: got {}, expected {expected}",
            body.len()
        )));
    }
    let chunk_path =
        std::path::PathBuf::from(&rec.storage_path).join(format!("chunk_{index:06}.bin"));
    let tmp_path = chunk_path.with_extension("bin.tmp");
    let mut file = tokio::fs::File::create(&tmp_path)
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    file.write_all(&body)
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    file.flush()
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    drop(file);
    tokio::fs::rename(&tmp_path, &chunk_path)
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    Ok(StatusCode::NO_CONTENT)
}

async fn blob_complete(
    State(st): State<Arc<AppState>>,
    Path(upload_id): Path<String>,
) -> Result<Json<BlobCompleteResp>, (StatusCode, String)> {
    let rec = st
        .db
        .get_blob(&upload_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::NOT_FOUND, "upload_id not found".into()))?;

    let dir = std::path::PathBuf::from(&rec.storage_path);
    let merged_path = dir.join("blob.enc");
    if rec.completed {
        if let Ok(meta) = tokio::fs::metadata(&merged_path).await {
            return Ok(Json(BlobCompleteResp {
                blob_id: upload_id,
                total_ciphertext_size: meta.len(),
            }));
        }
    }
    let existing = scan_existing_chunks(&dir);
    if existing.len() as u32 != rec.chunk_count {
        let missing: Vec<u32> = (0..rec.chunk_count)
            .filter(|i| !existing.contains(i))
            .collect();
        return Err(bad_request(format!("missing chunks: {missing:?}")));
    }

    let mut out = tokio::fs::File::create(&merged_path)
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    let mut total_written = 0u64;
    for idx in 0..rec.chunk_count {
        let cp = dir.join(format!("chunk_{idx:06}.bin"));
        let meta = tokio::fs::metadata(&cp)
            .await
            .map_err(|_| bad_request(format!("missing chunk {idx}")))?;
        if meta.len() != expected_chunk_len(&rec, idx) {
            return Err(bad_request(format!("chunk {idx} size mismatch")));
        }
        let mut chunk_file = tokio::fs::File::open(&cp)
            .await
            .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
        let copied = tokio::io::copy(&mut chunk_file, &mut out)
            .await
            .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
        total_written += copied;
        drop(chunk_file);
        let _ = tokio::fs::remove_file(&cp).await;
    }
    out.flush()
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    st.db
        .mark_blob_completed(&upload_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    Ok(Json(BlobCompleteResp {
        blob_id: upload_id,
        total_ciphertext_size: total_written,
    }))
}

async fn blob_download(
    State(st): State<Arc<AppState>>,
    Path(blob_id): Path<String>,
    headers: HeaderMap,
) -> Result<Response, (StatusCode, String)> {
    let rec = st
        .db
        .get_blob(&blob_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::NOT_FOUND, "blob not found".into()))?;
    if !rec.completed {
        return Err((StatusCode::CONFLICT, "blob upload not completed".into()));
    }

    let path = std::path::PathBuf::from(&rec.storage_path).join("blob.enc");
    let mut file = tokio::fs::File::open(&path)
        .await
        .map_err(|e| (StatusCode::NOT_FOUND, e.to_string()))?;
    let meta = file
        .metadata()
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    let total = meta.len();

    let range = headers
        .get(header::RANGE)
        .and_then(|v| v.to_str().ok())
        .and_then(|v| v.strip_prefix("bytes="))
        .and_then(|spec| {
            let (s, e) = spec.split_once('-')?;
            let start: u64 = s.parse().ok()?;
            let end: u64 = if e.is_empty() {
                total.saturating_sub(1)
            } else {
                e.parse().ok()?
            };
            Some((start, end.min(total.saturating_sub(1))))
        });

    if let Some((start, end)) = range {
        if start > end || start >= total {
            return Ok((
                StatusCode::RANGE_NOT_SATISFIABLE,
                [(header::CONTENT_RANGE, format!("bytes */{total}"))],
            )
                .into_response());
        }
        file.seek(std::io::SeekFrom::Start(start))
            .await
            .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
        let len = end - start + 1;
        let stream = ReaderStream::new(file.take(len));
        return Response::builder()
            .status(StatusCode::PARTIAL_CONTENT)
            .header(header::CONTENT_TYPE, "application/octet-stream")
            .header(header::CONTENT_LENGTH, len)
            .header(
                header::CONTENT_RANGE,
                format!("bytes {start}-{end}/{total}"),
            )
            .header(header::ACCEPT_RANGES, "bytes")
            .body(Body::from_stream(stream))
            .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()));
    }

    let stream = ReaderStream::new(file);
    Response::builder()
        .status(StatusCode::OK)
        .header(header::CONTENT_TYPE, "application/octet-stream")
        .header(header::CONTENT_LENGTH, total)
        .header(header::ACCEPT_RANGES, "bytes")
        .body(Body::from_stream(stream))
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))
}
