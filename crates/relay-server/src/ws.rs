use std::collections::HashSet;
use std::sync::Arc;
use std::time::{SystemTime, UNIX_EPOCH};

use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::State;
use axum::response::IntoResponse;
use crypto_e2ee::sender_keys::{GroupRole, GroupState};
use ed25519_dalek::{Signature, Verifier, VerifyingKey};
use prost::Message as ProstMessage;
use rand::RngCore;
use shared_proto::relay::{
    server_envelope, AuthChallenge, AuthResult, ContactGroupSnapshot, DeliverCipherMessage,
    GroupDissolved, GroupStateFetchResp, GroupStateSync, ListGroupsResp, PreKeyFetchResp,
    PresenceQueryResp, ServerEnvelope, TargetType,
};
use tokio::sync::mpsc;
use tracing::{info, warn};

use crate::state::AppState;

fn now_ms() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

pub async fn ws_handler(
    ws: WebSocketUpgrade,
    State(state): State<Arc<AppState>>,
) -> impl IntoResponse {
    ws.on_upgrade(move |socket| handle_socket(socket, state))
}

async fn handle_socket(mut socket: WebSocket, state: Arc<AppState>) {
    let mut nonce = [0u8; 32];
    rand::rngs::OsRng.fill_bytes(&mut nonce);

    let challenge = ServerEnvelope {
        seq_id: 1,
        payload: Some(server_envelope::Payload::AuthChallenge(AuthChallenge {
            nonce: nonce.to_vec(),
            server_timestamp_ms: now_ms(),
            server_fingerprint: state.cert_fingerprint.clone(),
        })),
    };
    if socket
        .send(Message::Binary(challenge.encode_to_vec().into()))
        .await
        .is_err()
    {
        return;
    }

    // Wait for AuthResponse
    let authed_user = match socket.recv().await {
        Some(Ok(Message::Binary(bytes))) => match ServerEnvelope::decode(bytes.as_ref()) {
            Ok(ServerEnvelope {
                payload: Some(server_envelope::Payload::AuthResponse(resp)),
                ..
            }) => match verify_login(&state, &resp.user_id, &nonce, &resp.signature) {
                Ok(()) => resp.user_id,
                Err(msg) => {
                    let fail = ServerEnvelope {
                        seq_id: 2,
                        payload: Some(server_envelope::Payload::AuthResult(AuthResult {
                            ok: false,
                            session_token: String::new(),
                            error_message: msg,
                        })),
                    };
                    let _ = socket.send(Message::Binary(fail.encode_to_vec().into())).await;
                    return;
                }
            },
            _ => return,
        },
        _ => return,
    };

    let (tx, mut rx) = mpsc::channel::<ServerEnvelope>(256);
    {
        let mut online = state.online.write().await;
        // Single-primary-device policy: kick any previous connection for this account.
        if let Some(old) = online.insert(authed_user.clone(), tx.clone()) {
            let kick = ServerEnvelope {
                seq_id: 0,
                payload: Some(server_envelope::Payload::AuthResult(AuthResult {
                    ok: false,
                    session_token: String::new(),
                    error_message: "已在其他设备登录".to_string(),
                })),
            };
            let _ = old.send(kick).await;
        }
    }
    let _ = state.db.touch_user_seen(&authed_user);

    let ok_env = ServerEnvelope {
        seq_id: 2,
        payload: Some(server_envelope::Payload::AuthResult(AuthResult {
            ok: true,
            session_token: format!("sess-{}-{}", authed_user, now_ms()),
            error_message: String::new(),
        })),
    };
    if socket
        .send(Message::Binary(ok_env.encode_to_vec().into()))
        .await
        .is_err()
    {
        state.online.write().await.remove(&authed_user);
        return;
    }
    info!(user_id = %authed_user, "WS client authenticated");

    // Shared contact-group snapshot is small metadata; send it right after auth
    // so a newly connected client immediately renders the same groups.
    if let Ok(Some(bytes)) = state.db.load_contact_groups() {
        if let Ok(snapshot) = ContactGroupSnapshot::decode(bytes.as_ref()) {
            let _ = tx
                .send(ServerEnvelope {
                    seq_id: 0,
                    payload: Some(server_envelope::Payload::ContactGroups(snapshot)),
                })
                .await;
        }
    }

    // Flush offline backlog
    if let Ok(envelopes) = state.db.fetch_offline_envelopes(&authed_user) {
        for env in envelopes {
            let pkt = ServerEnvelope {
                seq_id: 0,
                payload: Some(server_envelope::Payload::DeliverCipherMessage(
                    DeliverCipherMessage {
                        offline_id: env.id as u64,
                        msg_uuid: env.msg_uuid,
                        target_type: env.target_type,
                        sender_id: env.sender_id,
                        target_id: env.target_id,
                        group_epoch: env.group_epoch,
                        ciphertext_payload: env.ciphertext_payload,
                        sender_timestamp_ms: env.sender_timestamp_ms,
                    },
                )),
            };
            let _ = tx.send(pkt).await;
        }
    }

    // Replay queued group-state notices (e.g. this user was removed while offline).
    if let Ok(notices) = state.db.fetch_group_notices(&authed_user) {
        for n in notices {
            let pkt = ServerEnvelope {
                seq_id: 0,
                payload: Some(server_envelope::Payload::GroupStateSync(GroupStateSync {
                    group_id: n.group_id.clone(),
                    epoch: n.epoch,
                    signed_state_blob: n.signed_state_blob.clone(),
                })),
            };
            if tx.send(pkt).await.is_ok() {
                let _ = state.db.delete_group_notice(&authed_user, &n.group_id, n.epoch);
            }
        }
    }

    // Replay pending group-dissolved notices for offline members.
    if let Ok(list) = state.db.fetch_group_dissolves(&authed_user) {
        for d in list {
            let pkt = ServerEnvelope {
                seq_id: 0,
                payload: Some(server_envelope::Payload::GroupDissolved(GroupDissolved {
                    group_id: d.group_id.clone(),
                    dissolved_at_ms: d.dissolved_at_ms,
                    sender_id: d.sender_id.clone(),
                    sender_signature: d.sender_signature.clone(),
                })),
            };
            if tx.send(pkt).await.is_ok() {
                let _ = state.db.delete_group_dissolve(&authed_user, &d.group_id);
            }
        }
    }

    loop {
        tokio::select! {
            Some(out_env) = rx.recv() => {
                if socket.send(Message::Binary(out_env.encode_to_vec().into())).await.is_err() {
                    break;
                }
            }
            incoming = socket.recv() => {
                match incoming {
                    Some(Ok(Message::Binary(bytes))) => {
                        if let Ok(env) = ServerEnvelope::decode(bytes.as_ref()) {
                            handle_client_envelope(&state, &authed_user, &tx, env).await;
                        }
                    }
                    Some(Ok(Message::Close(_))) | None => break,
                    _ => {}
                }
            }
        }
    }

    state.online.write().await.remove(&authed_user);
    let _ = state.db.touch_user_seen(&authed_user);
    info!(user_id = %authed_user, "WS client disconnected");
}

fn verify_login(
    state: &AppState,
    user_id: &str,
    nonce: &[u8; 32],
    sig_bytes: &[u8],
) -> Result<(), String> {
    let user = state
        .db
        .get_user(user_id)
        .map_err(|e| e.to_string())?
        .ok_or_else(|| "unknown user_id".to_string())?;
    let pub_arr: [u8; 32] = user
        .ik_sign_pub
        .try_into()
        .map_err(|_| "corrupt stored key".to_string())?;
    let vk = VerifyingKey::from_bytes(&pub_arr).map_err(|_| "invalid key".to_string())?;
    let sig = Signature::from_slice(sig_bytes).map_err(|_| "invalid signature".to_string())?;
    vk.verify(nonce, &sig)
        .map_err(|_| "challenge signature verification failed".to_string())
}

async fn handle_client_envelope(
    state: &Arc<AppState>,
    sender_id: &str,
    sender_tx: &mpsc::Sender<ServerEnvelope>,
    env: ServerEnvelope,
) {
    match env.payload {
        Some(server_envelope::Payload::PrekeyFetchReq(req)) => {
            let resp = match state.db.get_user(&req.target_user_id) {
                Ok(Some(u)) => {
                    let opk = state.db.consume_one_opk(&req.target_user_id).ok().flatten();
                    PreKeyFetchResp {
                        found: true,
                        target_user_id: u.user_id,
                        ik_sign_pub: u.ik_sign_pub,
                        ik_dh_pub: u.ik_dh_pub,
                        identity_binding_sig: u.identity_binding_sig,
                        spk_id: u.spk_id,
                        spk_pub: u.spk_pub,
                        spk_sig: u.spk_sig,
                        has_opk: opk.is_some(),
                        opk_id: opk.as_ref().map(|(id, _)| *id).unwrap_or(0),
                        opk_pub: opk.map(|(_, p)| p).unwrap_or_default(),
                    }
                }
                _ => PreKeyFetchResp {
                    found: false,
                    target_user_id: req.target_user_id,
                    ..Default::default()
                },
            };
            let _ = sender_tx
                .send(ServerEnvelope {
                    seq_id: env.seq_id,
                    payload: Some(server_envelope::Payload::PrekeyFetchResp(resp)),
                })
                .await;
        }
        Some(server_envelope::Payload::PrekeyUpload(upload)) => {
            // Replenish OPKs / rotate SPK for an already-registered identity.
            let res = (|| -> anyhow::Result<()> {
                let ik_sign: [u8; 32] = upload
                    .ik_sign_pub
                    .as_slice()
                    .try_into()
                    .map_err(|_| anyhow::anyhow!("bad ik_sign"))?;
                let ik_dh: [u8; 32] = upload
                    .ik_dh_pub
                    .as_slice()
                    .try_into()
                    .map_err(|_| anyhow::anyhow!("bad ik_dh"))?;
                let spk_pub: [u8; 32] = upload
                    .spk_pub
                    .as_slice()
                    .try_into()
                    .map_err(|_| anyhow::anyhow!("bad spk"))?;
                let bundle = crypto_e2ee::identity::PreKeyBundle {
                    ik_sign_pub: ik_sign,
                    ik_dh_pub: ik_dh,
                    identity_binding_sig: upload.identity_binding_sig.clone(),
                    spk_id: upload.spk_id,
                    spk_pub,
                    spk_sig: upload.spk_sig.clone(),
                    opk: None,
                };
                bundle.verify()?;
                let opks: Vec<(u32, Vec<u8>)> = upload
                    .one_time_prekeys
                    .iter()
                    .filter_map(|o| {
                        let p: [u8; 32] = o.opk_pub.as_slice().try_into().ok()?;
                        Some((o.opk_id, p.to_vec()))
                    })
                    .collect();
                state.db.upsert_user(
                    sender_id,
                    &ik_sign,
                    &ik_dh,
                    &upload.identity_binding_sig,
                    upload.spk_id,
                    &spk_pub,
                    &upload.spk_sig,
                    "",
                    "",
                    &opks,
                )
            })();
            if let Err(e) = res {
                warn!(user = %sender_id, error = %e, "PreKeyUpload rejected");
            }
        }
        Some(server_envelope::Payload::SendCipherMessage(msg)) => {
            let target_type =
                TargetType::try_from(msg.target_type).unwrap_or(TargetType::Unspecified);
            let recipients: Vec<String> = match target_type {
                TargetType::Direct => vec![msg.target_id.clone()],
                TargetType::Group => {
                    match state.db.is_group_member(&msg.target_id, sender_id) {
                        Ok(true) => state
                            .db
                            .get_group_members(&msg.target_id)
                            .unwrap_or_default()
                            .into_iter()
                            .filter(|uid| uid != sender_id)
                            .collect(),
                        Ok(false) => {
                            warn!(user = %sender_id, group = %msg.target_id, "rejected group send from non-member");
                            Vec::new()
                        }
                        Err(_) => Vec::new(),
                    }
                }
                TargetType::Unspecified => Vec::new(),
            };

            for rcpt in recipients {
                let offline_id = state
                    .db
                    .store_offline_envelope(
                        &rcpt,
                        &msg.msg_uuid,
                        msg.target_type,
                        sender_id,
                        &msg.target_id,
                        msg.group_epoch,
                        &msg.ciphertext_payload,
                        msg.sender_timestamp_ms,
                    )
                    .unwrap_or(0);
                let _ = state
                    .db
                    .trim_offline_envelopes(&rcpt, state.cfg.max_offline_per_user);

                if let Some(rcpt_tx) = state.online.read().await.get(&rcpt).cloned() {
                    let deliver = ServerEnvelope {
                        seq_id: 0,
                        payload: Some(server_envelope::Payload::DeliverCipherMessage(
                            DeliverCipherMessage {
                                offline_id: offline_id as u64,
                                msg_uuid: msg.msg_uuid.clone(),
                                target_type: msg.target_type,
                                sender_id: sender_id.to_string(),
                                target_id: msg.target_id.clone(),
                                group_epoch: msg.group_epoch,
                                ciphertext_payload: msg.ciphertext_payload.clone(),
                                sender_timestamp_ms: msg.sender_timestamp_ms,
                            },
                        )),
                    };
                    let _ = rcpt_tx.send(deliver).await;
                }
            }
        }
        Some(server_envelope::Payload::DeliveryAck(ack)) => {
            if let Err(e) = state.db.ack_offline_envelopes(sender_id, &ack.msg_uuids) {
                warn!(error = %e, "failed to ack offline envelopes");
            }
        }
        Some(server_envelope::Payload::GroupStateSync(sync)) => {
            if let Ok(next_state) = serde_json::from_slice::<GroupState>(&sync.signed_state_blob) {
                let prev_state = state
                    .db
                    .get_group_state_blob(&sync.group_id)
                    .ok()
                    .flatten()
                    .and_then(|b| serde_json::from_slice::<GroupState>(&b).ok());

                if GroupState::verify_transition(prev_state.as_ref(), &next_state).is_ok() {
                    let old_members = state.db.get_group_members(&sync.group_id).unwrap_or_default();
                    let members: Vec<(String, i32)> = next_state
                        .members
                        .iter()
                        .map(|m| {
                            (
                                m.user_id.clone(),
                                match m.role {
                                    GroupRole::Owner => 2,
                                    GroupRole::Admin => 1,
                                    GroupRole::Member => 0,
                                },
                            )
                        })
                        .collect();
                    if let Err(e) = state.db.save_group_state(
                        &next_state.group_id,
                        next_state.epoch,
                        &sync.signed_state_blob,
                        &members,
                    ) {
                        warn!(error = %e, "failed to persist group state");
                        return;
                    }
                    let new_ids: HashSet<&str> = members.iter().map(|(u, _)| u.as_str()).collect();
                    let mut targets: Vec<String> = Vec::new();
                    for uid in &old_members {
                        if !new_ids.contains(uid.as_str()) && !targets.contains(uid) {
                            targets.push(uid.clone());
                        }
                    }
                    for (uid, _) in &members {
                        if !targets.contains(uid) {
                            targets.push(uid.clone());
                        }
                    }
                    // Fan out the new signed state to both remaining and removed
                    // members. Removed offline members get a queued notice so they
                    // also learn about the loss of membership.
                    for uid in targets {
                        if uid == sender_id {
                            continue;
                        }
                        let removed = !new_ids.contains(uid.as_str());
                        if removed {
                            if let Err(e) = state.db.queue_group_notice(
                                &uid,
                                &next_state.group_id,
                                next_state.epoch,
                                &sync.signed_state_blob,
                            ) {
                                warn!(error = %e, "failed to queue group notice");
                            }
                        }
                        let rcpt_tx = {
                            let online = state.online.read().await;
                            online.get(&uid).cloned()
                        };
                        if let Some(tx) = rcpt_tx {
                            let delivered = tx
                                .send(ServerEnvelope {
                                    seq_id: 0,
                                    payload: Some(server_envelope::Payload::GroupStateSync(
                                        GroupStateSync {
                                            group_id: next_state.group_id.clone(),
                                            epoch: next_state.epoch,
                                            signed_state_blob: sync.signed_state_blob.clone(),
                                        },
                                    )),
                                })
                                .await
                                .is_ok();
                            if delivered && removed {
                                let _ = state.db.delete_group_notice(
                                    &uid,
                                    &next_state.group_id,
                                    next_state.epoch,
                                );
                            }
                        }
                    }
                } else {
                    warn!(group_id = %sync.group_id, "rejected invalid signed GroupState transition");
                }
            }
        }
        Some(server_envelope::Payload::DissolveGroupReq(req)) => {
            let group_id = req.group_id.trim().to_string();
            if group_id.is_empty() {
                return;
            }
            const WINDOW_MS: i64 = 5 * 60 * 1000;
            if (now_ms() - req.timestamp_ms).abs() > WINDOW_MS {
                warn!(user = %sender_id, group = %group_id, "rejected DissolveGroupReq outside timestamp window");
                return;
            }
            match state.db.group_member_role(&group_id, sender_id) {
                Ok(Some(2)) => {}
                _ => {
                    warn!(user = %sender_id, group = %group_id, "rejected DissolveGroupReq: not group owner");
                    return;
                }
            }
            let canonical =
                shared_proto::signing::dissolve_group_payload(&group_id, req.timestamp_ms);
            if !verify_identity_signature(
                state,
                sender_id,
                canonical.as_bytes(),
                &req.sender_signature,
            ) {
                warn!(user = %sender_id, group = %group_id, "rejected DissolveGroupReq with invalid signature");
                return;
            }
            let members = state.db.get_group_members(&group_id).unwrap_or_default();
            if let Err(e) = state.db.dissolve_group(&group_id) {
                warn!(error = %e, "failed to dissolve group");
                return;
            }
            let notice = GroupDissolved {
                group_id: group_id.clone(),
                dissolved_at_ms: req.timestamp_ms,
                sender_id: sender_id.to_string(),
                sender_signature: req.sender_signature.clone(),
            };
            let _ = sender_tx
                .send(ServerEnvelope {
                    seq_id: env.seq_id,
                    payload: Some(server_envelope::Payload::GroupDissolved(notice.clone())),
                })
                .await;
            for rcpt in members.into_iter().filter(|u| u != sender_id) {
                if let Err(e) = state.db.queue_group_dissolve(
                    &rcpt,
                    &group_id,
                    sender_id,
                    req.timestamp_ms,
                    &req.sender_signature,
                ) {
                    warn!(error = %e, "failed to queue group dissolve notice");
                }
                let rcpt_tx = {
                    let online = state.online.read().await;
                    online.get(&rcpt).cloned()
                };
                if let Some(rcpt_tx) = rcpt_tx {
                    let delivered = rcpt_tx
                        .send(ServerEnvelope {
                            seq_id: 0,
                            payload: Some(server_envelope::Payload::GroupDissolved(notice.clone())),
                        })
                        .await
                        .is_ok();
                    if delivered {
                        let _ = state.db.delete_group_dissolve(&rcpt, &group_id);
                    }
                }
            }
        }
        Some(server_envelope::Payload::GroupStateFetchReq(req)) => {
            let (found, epoch, blob) = match state.db.get_group_state_blob(&req.group_id) {
                Ok(Some(b)) => {
                    let epoch = serde_json::from_slice::<GroupState>(&b)
                        .map(|s| s.epoch)
                        .unwrap_or(0);
                    (true, epoch, b)
                }
                _ => (false, 0, Vec::new()),
            };
            let chain = state
                .db
                .get_group_state_chain(&req.group_id)
                .unwrap_or_default();
            let _ = sender_tx
                .send(ServerEnvelope {
                    seq_id: env.seq_id,
                    payload: Some(server_envelope::Payload::GroupStateFetchResp(
                        GroupStateFetchResp {
                            found,
                            group_id: req.group_id,
                            epoch,
                            signed_state_blob: blob,
                            chain,
                        },
                    )),
                })
                .await;
        }
        Some(server_envelope::Payload::ListGroupsReq(_)) => {
            let ids = state.db.list_groups_for_user(sender_id).unwrap_or_default();
            let _ = sender_tx
                .send(ServerEnvelope {
                    seq_id: env.seq_id,
                    payload: Some(server_envelope::Payload::ListGroupsResp(ListGroupsResp {
                        group_ids: ids,
                    })),
                })
                .await;
        }
        Some(server_envelope::Payload::PresenceQueryReq(req)) => {
            let online = state.online.read().await;
            let online_user_ids = req
                .user_ids
                .iter()
                .filter(|u| online.contains_key(*u))
                .cloned()
                .collect();
            drop(online);
            let _ = sender_tx
                .send(ServerEnvelope {
                    seq_id: env.seq_id,
                    payload: Some(server_envelope::Payload::PresenceQueryResp(
                        PresenceQueryResp { online_user_ids },
                    )),
                })
                .await;
        }
        Some(server_envelope::Payload::ContactGroups(snapshot)) => {
            // A shared LAN address-book grouping. Validate shape and size before
            // persisting; this is metadata, never message content.
            if snapshot.groups.len() > 100
                || snapshot.groups.iter().any(|g| {
                    g.name.trim().is_empty()
                        || g.name.chars().count() > 40
                        || g.member_ids.len() > 500
                })
            {
                warn!(user = %sender_id, "rejected invalid contact group snapshot");
                return;
            }
            let mut snapshot = snapshot;
            snapshot.updated_by = sender_id.to_string();
            snapshot.updated_at_ms = now_ms();
            if let Err(e) = state.db.save_contact_groups(
                &snapshot.encode_to_vec(),
                sender_id,
                snapshot.updated_at_ms,
            ) {
                warn!(error = %e, "failed to persist contact groups");
                return;
            }
            // Everyone on this relay shares the grouping, so fan it out to all
            // online users (including the sender, which makes its edit durable).
            let online = state.online.read().await;
            for tx in online.values() {
                let _ = tx
                    .send(ServerEnvelope {
                        seq_id: 0,
                        payload: Some(server_envelope::Payload::ContactGroups(snapshot.clone())),
                    })
                    .await;
            }
        }
        _ => {}
    }
}

fn verify_identity_signature(
    state: &AppState,
    user_id: &str,
    message: &[u8],
    sig_bytes: &[u8],
) -> bool {
    let Ok(Some(user)) = state.db.get_user(user_id) else {
        return false;
    };
    let Ok(key) = <[u8; 32]>::try_from(user.ik_sign_pub.as_slice()) else {
        return false;
    };
    let Ok(vk) = VerifyingKey::from_bytes(&key) else {
        return false;
    };
    let Ok(sig) = Signature::from_slice(sig_bytes) else {
        return false;
    };
    vk.verify(message, &sig).is_ok()
}
