use std::path::PathBuf;
use std::pin::Pin;
use std::sync::Arc;
use std::task::{Context, Poll};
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
use sha2::{Digest, Sha256};
use tokio::io::{AsyncRead, AsyncReadExt, AsyncSeekExt, AsyncWriteExt};
use tokio_util::io::ReaderStream;
use uuid::Uuid;

use crate::config::DirectoryMode;
use crate::db::BlobRecord;
use crate::state::{AppState, BlobAccessError, BlobAccessGuard};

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
    #[serde(default)]
    pub mime_type: String,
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

#[derive(Serialize)]
struct ApiErrorBody {
    code: &'static str,
    message: String,
}

fn api_error(status: StatusCode, code: &'static str, message: impl Into<String>) -> Response {
    (status, Json(ApiErrorBody { code, message: message.into() })).into_response()
}

fn internal_error<E: std::fmt::Display>(e: E) -> Response {
    api_error(
        StatusCode::INTERNAL_SERVER_ERROR,
        "INTERNAL_ERROR",
        e.to_string(),
    )
}

fn blob_access_error(e: BlobAccessError) -> Response {
    match e {
        BlobAccessError::NotFound => api_error(StatusCode::NOT_FOUND, "FILE_NOT_FOUND", "blob not found"),
        BlobAccessError::Expired => api_error(
            StatusCode::GONE,
            "FILE_EXPIRED",
            "file retention period has expired",
        ),
        BlobAccessError::NotReady => api_error(
            StatusCode::CONFLICT,
            "FILE_NOT_READY",
            "blob upload not completed",
        ),
        BlobAccessError::Db(msg) => api_error(StatusCode::INTERNAL_SERVER_ERROR, "INTERNAL_ERROR", msg),
    }
}

/// Wraps the file stream so the active-transfer guard is held until the
/// response body is fully consumed (or dropped by the client).
struct GuardedReader<R> {
    inner: R,
    _guard: BlobAccessGuard,
}

impl<R: AsyncRead + Unpin> AsyncRead for GuardedReader<R> {
    fn poll_read(
        self: Pin<&mut Self>,
        cx: &mut Context<'_>,
        buf: &mut tokio::io::ReadBuf<'_>,
    ) -> Poll<std::io::Result<()>> {
        let this = self.get_mut();
        Pin::new(&mut this.inner).poll_read(cx, buf)
    }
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
        .route(
            "/api/v1/backup",
            get(backup_download).put(backup_upload),
        )
        .route("/api/v1/backup/meta", get(backup_meta))
        .route("/api/v1/backup/versions", get(backup_versions))
        .layer(DefaultBodyLimit::max(64 * 1024 * 1024))
}

async fn health(State(st): State<Arc<AppState>>) -> impl IntoResponse {
    Json(serde_json::json!({
        "status": "ok",
        "name": st.cfg.server_name,
        "fingerprint": st.cert_fingerprint,
        "max_blob_size": st.cfg.max_blob_size,
        "blob_ttl_hours": st.cfg.blob_ttl_hours,
        "cleanup_interval_secs": st.cfg.cleanup_interval_secs,
        "max_storage_bytes": st.cfg.max_storage_bytes,
        "max_storage_per_user_bytes": st.cfg.max_storage_per_user_bytes,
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
) -> Result<StatusCode, Response> {
    let user_id = verify_blob_delete_auth(&st, &headers, &blob_id)
        .map_err(|(status, msg)| api_error(status, "UNAUTHORIZED", msg))?;
    let rec = st
        .db
        .get_blob(&blob_id)
        .map_err(internal_error)?
        .ok_or_else(|| api_error(StatusCode::NOT_FOUND, "FILE_NOT_FOUND", "blob not found"))?;
    if rec.uploader_id != user_id {
        return Err(api_error(
            StatusCode::FORBIDDEN,
            "FORBIDDEN",
            "only the uploader can delete this blob",
        ));
    }
    st.db
        .mark_blob_deleting(&blob_id)
        .map_err(internal_error)?;
    // Active transfers defer physical removal; the janitor retries the
    // deleting row once the in-flight operation finishes.
    crate::purge_blob_if_idle(&st, &rec).map_err(internal_error)?;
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
) -> Result<Json<BlobInitResp>, Response> {
    if req.total_size == 0 || req.total_size > st.cfg.max_blob_size || req.chunk_size == 0 {
        return Err(api_error(StatusCode::BAD_REQUEST, "INVALID_REQUEST", "invalid blob size"));
    }
    if req.chunk_size > 8 * 1024 * 1024 {
        return Err(api_error(
            StatusCode::BAD_REQUEST,
            "INVALID_REQUEST",
            "chunk_size too large (max 8 MiB)",
        ));
    }

    if let Some(existing_id) = req.upload_id.as_deref() {
        if let Some(rec) = st
            .db
            .get_blob(existing_id)
            .map_err(internal_error)?
        {
            // Never renew an expired or deleting upload session; fall through
            // to a fresh object so TTL is always anchored to upload creation.
            if !rec.deleting && rec.expires_at > now_secs() {
                if rec.uploader_id != req.uploader_id
                    || rec.total_size != req.total_size
                    || rec.chunk_size != req.chunk_size
                {
                    return Err(api_error(
                        StatusCode::CONFLICT,
                        "UPLOAD_MISMATCH",
                        "resume parameters mismatch",
                    ));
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
        }
        // Expired/unknown upload id: start a fresh upload.
    }

    let chunk_count = req
        .total_size
        .div_ceil(req.chunk_size as u64)
        .max(1) as u32;
    // Each ciphertext chunk carries a 16-byte Poly1305 tag.
    let ciphertext_size = req
        .total_size
        .saturating_add((chunk_count as u64).saturating_mul(16));

    // Serialize quota checks with new allocation so concurrent inits cannot
    // overshoot the configured caps.
    let _quota_guard = st.quota_lock.lock().unwrap();
    let (used_total, used_user) = st
        .db
        .blob_storage_used(&req.uploader_id)
        .map_err(internal_error)?;
    if used_total.saturating_add(ciphertext_size) > st.cfg.max_storage_bytes
        || used_user.saturating_add(ciphertext_size) > st.cfg.max_storage_per_user_bytes
    {
        return Err(api_error(
            StatusCode::INSUFFICIENT_STORAGE,
            "FILE_QUOTA_EXCEEDED",
            "attachment storage quota exceeded",
        ));
    }

    let upload_id = Uuid::new_v4().to_string();
    let blob_dir = st.blob_dir.join(&upload_id);
    std::fs::create_dir_all(&blob_dir).map_err(internal_error)?;

    let created_at = now_secs();
    let expires_at = created_at + (st.cfg.blob_ttl_hours as i64) * 3600;
    let mime_type: String = req.mime_type.chars().take(128).collect();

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
            created_at,
            mime_type,
            ciphertext_size,
            deleting: false,
        })
        .map_err(internal_error)?;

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
) -> Result<StatusCode, Response> {
    let (rec, _guard) = st
        .acquire_blob_access(&upload_id, false)
        .map_err(blob_access_error)?;
    if rec.completed {
        return Err(api_error(
            StatusCode::CONFLICT,
            "UPLOAD_COMPLETED",
            "upload already completed",
        ));
    }
    if index >= rec.chunk_count {
        return Err(api_error(
            StatusCode::BAD_REQUEST,
            "INVALID_REQUEST",
            "chunk index out of range",
        ));
    }
    let expected = expected_chunk_len(&rec, index);
    if body.len() as u64 != expected {
        return Err(api_error(
            StatusCode::BAD_REQUEST,
            "INVALID_REQUEST",
            format!(
                "chunk {index} size mismatch: got {}, expected {expected}",
                body.len()
            ),
        ));
    }
    let chunk_path = PathBuf::from(&rec.storage_path).join(format!("chunk_{index:06}.bin"));
    let tmp_path = chunk_path.with_extension("bin.tmp");
    let mut file = tokio::fs::File::create(&tmp_path)
        .await
        .map_err(internal_error)?;
    file.write_all(&body).await.map_err(internal_error)?;
    file.flush().await.map_err(internal_error)?;
    drop(file);
    tokio::fs::rename(&tmp_path, &chunk_path)
        .await
        .map_err(internal_error)?;
    Ok(StatusCode::NO_CONTENT)
}

async fn blob_complete(
    State(st): State<Arc<AppState>>,
    Path(upload_id): Path<String>,
) -> Result<Json<BlobCompleteResp>, Response> {
    let (rec, _guard) = st
        .acquire_blob_access(&upload_id, false)
        .map_err(blob_access_error)?;

    let dir = PathBuf::from(&rec.storage_path);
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
        return Err(api_error(
            StatusCode::BAD_REQUEST,
            "INVALID_REQUEST",
            format!("missing chunks: {missing:?}"),
        ));
    }

    let mut out = tokio::fs::File::create(&merged_path)
        .await
        .map_err(internal_error)?;

    let mut total_written = 0u64;
    for idx in 0..rec.chunk_count {
        let cp = dir.join(format!("chunk_{idx:06}.bin"));
        let meta = tokio::fs::metadata(&cp)
            .await
            .map_err(|_| {
                api_error(
                    StatusCode::BAD_REQUEST,
                    "INVALID_REQUEST",
                    format!("missing chunk {idx}"),
                )
            })?;
        if meta.len() != expected_chunk_len(&rec, idx) {
            return Err(api_error(
                StatusCode::BAD_REQUEST,
                "INVALID_REQUEST",
                format!("chunk {idx} size mismatch"),
            ));
        }
        let mut chunk_file = tokio::fs::File::open(&cp).await.map_err(internal_error)?;
        let copied = tokio::io::copy(&mut chunk_file, &mut out)
            .await
            .map_err(internal_error)?;
        total_written += copied;
        drop(chunk_file);
        let _ = tokio::fs::remove_file(&cp).await;
    }
    out.flush().await.map_err(internal_error)?;

    st.db
        .mark_blob_completed(&upload_id)
        .map_err(internal_error)?;

    Ok(Json(BlobCompleteResp {
        blob_id: upload_id,
        total_ciphertext_size: total_written,
    }))
}

async fn blob_download(
    State(st): State<Arc<AppState>>,
    Path(blob_id): Path<String>,
    headers: HeaderMap,
) -> Result<Response, Response> {
    // Lazy TTL check runs on every download using server time, regardless of
    // whether the background janitor has already removed expired ciphertext.
    let (rec, guard) = st
        .acquire_blob_access(&blob_id, true)
        .map_err(blob_access_error)?;

    let path = PathBuf::from(&rec.storage_path).join("blob.enc");
    let mut file = match tokio::fs::File::open(&path).await {
        Ok(f) => f,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {
            return Err(api_error(
                StatusCode::NOT_FOUND,
                "FILE_NOT_FOUND",
                "blob file missing",
            ));
        }
        Err(e) => return Err(internal_error(e)),
    };
    let meta = file.metadata().await.map_err(internal_error)?;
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
            .map_err(internal_error)?;
        let len = end - start + 1;
        let reader = GuardedReader {
            inner: file.take(len),
            _guard: guard,
        };
        let stream = ReaderStream::new(reader);
        return Response::builder()
            .status(StatusCode::PARTIAL_CONTENT)
            .header(header::CONTENT_TYPE, "application/octet-stream")
            .header(header::CONTENT_LENGTH, len)
            .header(header::CONTENT_RANGE, format!("bytes {start}-{end}/{total}"))
            .header(header::ACCEPT_RANGES, "bytes")
            .body(Body::from_stream(stream))
            .map_err(internal_error);
    }

    let reader = GuardedReader {
        inner: file,
        _guard: guard,
    };
    let stream = ReaderStream::new(reader);
    Response::builder()
        .status(StatusCode::OK)
        .header(header::CONTENT_TYPE, "application/octet-stream")
        .header(header::CONTENT_LENGTH, total)
        .header(header::ACCEPT_RANGES, "bytes")
        .body(Body::from_stream(stream))
        .map_err(internal_error)
}

// ---------------------------------------------------------------------------
// Encrypted full-migration backup storage
// ---------------------------------------------------------------------------
//
// The relay only stores opaque client-encrypted packages. Upload/auth use the
// account's Ed25519 identity key; a brand-new device without the identity
// private key may authenticate a download with a second Ed25519 key derived
// from the user's backup password. The relay stores only that key's public
// half, so the password and plaintext key material never reach the server.

#[derive(Deserialize, Default)]
pub struct BackupMetaQuery {
    pub user_id: Option<String>,
}

#[derive(Deserialize, Default)]
pub struct BackupDownloadQuery {
    pub version: Option<i64>,
}

#[derive(Serialize)]
pub struct BackupPutResp {
    pub ok: bool,
    pub version: i64,
    pub size: i64,
    pub sha256: String,
    pub updated_at_ms: i64,
    pub duplicate: bool,
}

fn hdr(headers: &HeaderMap, name: &str) -> Option<String> {
    headers
        .get(name)
        .and_then(|v| v.to_str().ok())
        .map(|s| s.trim().to_string())
        .filter(|s| !s.is_empty())
}

fn verify_pubkey_sig(
    pubkey_bytes: &[u8],
    canonical: &str,
    sig_hex: &str,
) -> Result<(), (StatusCode, String)> {
    let key: [u8; 32] = pubkey_bytes
        .try_into()
        .map_err(|_| (StatusCode::UNAUTHORIZED, "corrupt stored key".into()))?;
    let vk = VerifyingKey::from_bytes(&key)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "invalid public key".into()))?;
    let sig_bytes = hex::decode(sig_hex)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "bad signature hex".into()))?;
    let sig = Signature::from_slice(&sig_bytes)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "bad signature".into()))?;
    vk.verify(canonical.as_bytes(), &sig)
        .map_err(|_| (StatusCode::UNAUTHORIZED, "signature verification failed".into()))
}

fn require_fresh_ts(ts: i64) -> Result<(), (StatusCode, String)> {
    const WINDOW_MS: i64 = 5 * 60 * 1000;
    if (now_ms() - ts).abs() > WINDOW_MS {
        return Err((StatusCode::UNAUTHORIZED, "timestamp out of window".into()));
    }
    Ok(())
}

fn backup_dir_name(user_id: &str) -> String {
    hex::encode(Sha256::digest(user_id.as_bytes()))
}

async fn backup_meta(
    State(st): State<Arc<AppState>>,
    Query(q): Query<BackupMetaQuery>,
) -> Result<Json<serde_json::Value>, (StatusCode, String)> {
    let user_id = q.user_id.unwrap_or_default().trim().to_string();
    if user_id.is_empty() || user_id.len() > 64 {
        return Err(bad_request("invalid user_id"));
    }
    match st
        .db
        .get_backup_meta(&user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
    {
        Some(meta) => Ok(Json(serde_json::json!({
            "exists": true,
            "user_id": meta.user_id,
            "version": meta.current_version,
            "size": meta.size,
            "sha256": meta.sha256,
            "updated_at": meta.updated_at,
            "recovery_pub_hex": hex::encode(&meta.recovery_pub),
            "kdf": {
                "algorithm": meta.kdf_algo,
                "iterations": meta.kdf_iterations,
                "salt_hex": hex::encode(&meta.salt),
            }
        }))),
        None => Ok(Json(serde_json::json!({ "exists": false }))),
    }
}

async fn backup_upload(
    State(st): State<Arc<AppState>>,
    headers: HeaderMap,
    body: Bytes,
) -> Result<Json<BackupPutResp>, (StatusCode, String)> {
    let user_id = hdr(&headers, "x-user-id")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-User-Id".into()))?;
    let ts: i64 = hdr(&headers, "x-timestamp")
        .and_then(|s| s.parse().ok())
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Timestamp".into()))?;
    let sig_hex = hdr(&headers, "x-signature")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Signature".into()))?;
    require_fresh_ts(ts)?;

    if body.is_empty() {
        return Err(bad_request("backup package is empty"));
    }
    if body.len() as u64 > st.cfg.max_backup_size {
        return Err((
            StatusCode::PAYLOAD_TOO_LARGE,
            format!(
                "backup package too large ({} bytes > {} bytes)",
                body.len(),
                st.cfg.max_backup_size
            ),
        ));
    }

    let recovery_pub_hex = hdr(&headers, "x-backup-recovery-pub")
        .ok_or_else(|| bad_request("missing X-Backup-Recovery-Pub"))?
        .to_lowercase();
    let recovery_pub = hex::decode(&recovery_pub_hex)
        .map_err(|_| bad_request("invalid X-Backup-Recovery-Pub"))?;
    if recovery_pub.len() != 32 {
        return Err(bad_request("X-Backup-Recovery-Pub must be 32 bytes"));
    }
    let kdf_algo = hdr(&headers, "x-backup-kdf-algo")
        .ok_or_else(|| bad_request("missing X-Backup-Kdf-Algo"))?;
    if kdf_algo != "PBKDF2-HMAC-SHA256" {
        return Err(bad_request("unsupported backup KDF algorithm"));
    }
    let kdf_iterations: i64 = hdr(&headers, "x-backup-kdf-iterations")
        .and_then(|s| s.parse().ok())
        .ok_or_else(|| bad_request("invalid X-Backup-Kdf-Iterations"))?;
    if !(100_000..=1_000_000).contains(&kdf_iterations) {
        return Err(bad_request("backup KDF iterations out of range"));
    }
    let salt_hex = hdr(&headers, "x-backup-salt")
        .ok_or_else(|| bad_request("missing X-Backup-Salt"))?
        .to_lowercase();
    let salt = hex::decode(&salt_hex).map_err(|_| bad_request("invalid X-Backup-Salt"))?;
    if salt.len() != 16 {
        return Err(bad_request("X-Backup-Salt must be 16 bytes"));
    }
    let overwrite = match hdr(&headers, "x-backup-overwrite").as_deref() {
        None | Some("0") | Some("false") => false,
        Some("1") | Some("true") => true,
        _ => return Err(bad_request("invalid X-Backup-Overwrite")),
    };

    let user = st
        .db
        .get_user(&user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::UNAUTHORIZED, "unknown user".into()))?;
    let sha256_hex = hex::encode(Sha256::digest(&body));
    let canonical = shared_proto::signing::backup_put_payload(
        &user_id,
        ts,
        &sha256_hex,
        overwrite,
        &recovery_pub_hex,
    );
    verify_pubkey_sig(&user.ik_sign_pub, &canonical, &sig_hex)?;

    let _guard = st.backup_lock.lock().await;
    let existing = st
        .db
        .get_backup_meta(&user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    if let Some(meta) = &existing {
        if meta.sha256 == sha256_hex && meta.size == body.len() as i64 {
            // Idempotent duplicate upload: do not allocate a new version.
            return Ok(Json(BackupPutResp {
                ok: true,
                version: meta.current_version,
                size: meta.size,
                sha256: meta.sha256.clone(),
                updated_at_ms: meta.updated_at * 1000,
                duplicate: true,
            }));
        }
        if !overwrite {
            return Err((
                StatusCode::CONFLICT,
                format!(
                    "backup already exists at version {}; set overwrite=1 to replace",
                    meta.current_version
                ),
            ));
        }
    }

    let version = existing
        .as_ref()
        .map(|m| m.current_version + 1)
        .unwrap_or(1);
    let dir = st
        .cfg
        .data_dir
        .join("backups")
        .join(backup_dir_name(&user_id));
    tokio::fs::create_dir_all(&dir)
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    let final_path = dir.join(format!("v{version:08}.lanwx"));
    let tmp_path = dir.join(format!("v{version:08}.lanwx.tmp"));
    tokio::fs::write(&tmp_path, &body)
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    tokio::fs::rename(&tmp_path, &final_path)
        .await
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;

    let updated_at = now_secs();
    let stored_path = final_path.to_string_lossy().into_owned();
    if let Err(e) = st.db.save_backup_version(
        &user_id,
        version,
        &sha256_hex,
        body.len() as i64,
        &stored_path,
        &recovery_pub,
        &kdf_algo,
        kdf_iterations,
        &salt,
        updated_at,
    ) {
        let _ = tokio::fs::remove_file(&final_path).await;
        return Err((StatusCode::INTERNAL_SERVER_ERROR, e.to_string()));
    }

    // Keep the current version plus the two most recent previous versions.
    if let Ok(versions) = st.db.list_backup_versions(&user_id) {
        for old in versions.into_iter().filter(|v| v.version <= version - 3) {
            let _ = st.db.delete_backup_version(&user_id, old.version);
            let _ = tokio::fs::remove_file(&old.storage_path).await;
        }
    }

    Ok(Json(BackupPutResp {
        ok: true,
        version,
        size: body.len() as i64,
        sha256: sha256_hex,
        updated_at_ms: updated_at * 1000,
        duplicate: false,
    }))
}

async fn backup_download(
    State(st): State<Arc<AppState>>,
    Query(q): Query<BackupDownloadQuery>,
    headers: HeaderMap,
) -> Result<Response, (StatusCode, String)> {
    let user_id = hdr(&headers, "x-user-id")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-User-Id".into()))?;
    let ts: i64 = hdr(&headers, "x-timestamp")
        .and_then(|s| s.parse().ok())
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Timestamp".into()))?;
    let sig_hex = hdr(&headers, "x-signature")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Signature".into()))?;
    require_fresh_ts(ts)?;

    let meta = st
        .db
        .get_backup_meta(&user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::NOT_FOUND, "no migration backup for this account".into()))?;

    let auth_mode = hdr(&headers, "x-backup-auth").unwrap_or_else(|| "identity".into());
    if auth_mode.eq_ignore_ascii_case("recovery") {
        let canonical = shared_proto::signing::backup_recover_payload(&user_id, ts);
        verify_pubkey_sig(&meta.recovery_pub, &canonical, &sig_hex)?;
    } else {
        let user = st
            .db
            .get_user(&user_id)
            .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
            .ok_or((StatusCode::UNAUTHORIZED, "unknown user".into()))?;
        let canonical = shared_proto::signing::backup_get_payload(&user_id, ts);
        verify_pubkey_sig(&user.ik_sign_pub, &canonical, &sig_hex)?;
    }

    let version = q.version.unwrap_or(meta.current_version);
    if version < 1 || version > meta.current_version {
        return Err((StatusCode::NOT_FOUND, "backup version not found".into()));
    }
    let rec = st
        .db
        .get_backup_version(&user_id, version)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::NOT_FOUND, "backup version expired".into()))?;
    let bytes = tokio::fs::read(&rec.storage_path)
        .await
        .map_err(|_| (StatusCode::NOT_FOUND, "backup file missing".into()))?;
    let digest = hex::encode(Sha256::digest(&bytes));
    if digest != rec.sha256 || bytes.len() as i64 != rec.size {
        return Err((
            StatusCode::INTERNAL_SERVER_ERROR,
            "stored backup integrity check failed".into(),
        ));
    }

    Response::builder()
        .status(StatusCode::OK)
        .header(header::CONTENT_TYPE, "application/octet-stream")
        .header(header::CONTENT_LENGTH, bytes.len())
        .header("x-backup-version", version)
        .header("x-backup-sha256", rec.sha256)
        .header(
            header::CONTENT_DISPOSITION,
            format!("attachment; filename=\"lanwechat-backup-v{version}.lanwx\""),
        )
        .body(Body::from(bytes))
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))
}

async fn backup_versions(
    State(st): State<Arc<AppState>>,
    headers: HeaderMap,
) -> Result<Json<serde_json::Value>, (StatusCode, String)> {
    let user_id = hdr(&headers, "x-user-id")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-User-Id".into()))?;
    let ts: i64 = hdr(&headers, "x-timestamp")
        .and_then(|s| s.parse().ok())
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Timestamp".into()))?;
    let sig_hex = hdr(&headers, "x-signature")
        .ok_or((StatusCode::UNAUTHORIZED, "missing X-Signature".into()))?;
    require_fresh_ts(ts)?;
    let user = st
        .db
        .get_user(&user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?
        .ok_or((StatusCode::UNAUTHORIZED, "unknown user".into()))?;
    let canonical = shared_proto::signing::backup_get_payload(&user_id, ts);
    verify_pubkey_sig(&user.ik_sign_pub, &canonical, &sig_hex)?;
    let versions = st
        .db
        .list_backup_versions(&user_id)
        .map_err(|e| (StatusCode::INTERNAL_SERVER_ERROR, e.to_string()))?;
    Ok(Json(serde_json::json!({
        "versions": versions.into_iter().map(|v| serde_json::json!({
            "version": v.version,
            "size": v.size,
            "sha256": v.sha256,
            "created_at": v.created_at,
        })).collect::<Vec<_>>()
    })))
}
