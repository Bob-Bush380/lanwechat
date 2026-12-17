use std::sync::Arc;
use std::time::{Duration, Instant};

use prost::Message as ProstMessage;
use shared_proto::ipc;
use bytes::{Buf, BytesMut};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::sync::{broadcast, mpsc};
use tracing::{debug, info, warn};

use crate::app_core::AppCore;

#[cfg(unix)]
use tokio::net::{UnixListener, UnixStream};

#[cfg(windows)]
use tokio::net::windows::named_pipe::{NamedPipeServer, ServerOptions};

const PROTOCOL_VERSION: u32 = 2;
const MAX_FRAME: usize = 16 * 1024 * 1024;

fn frame(packet: &ipc::IpcPacket) -> Vec<u8> {
    let body = packet.encode_to_vec();
    let mut out = Vec::with_capacity(4 + body.len());
    out.extend_from_slice(&(body.len() as u32).to_be_bytes());
    out.extend_from_slice(&body);
    out
}

fn err_response(message: impl Into<String>) -> ipc::AppResponse {
    ipc::AppResponse {
        ok: false,
        error: message.into(),
        result: None,
    }
}

fn ok_response(result: ipc::app_response::Result) -> ipc::AppResponse {
    ipc::AppResponse {
        ok: true,
        error: String::new(),
        result: Some(result),
    }
}

pub async fn run(core: Arc<AppCore>, endpoint: String, token: String) -> anyhow::Result<()> {
    #[cfg(windows)]
    {
        run_windows(core, endpoint, token).await
    }
    #[cfg(unix)]
    {
        run_unix(core, endpoint, token).await
    }
}

#[cfg(windows)]
async fn run_windows(core: Arc<AppCore>, endpoint: String, token: String) -> anyhow::Result<()> {
    info!(endpoint = %endpoint, "IPC named-pipe server listening");
    loop {
        let server = ServerOptions::new()
            .first_pipe_instance(false)
            .create(&endpoint)?;
        server.connect().await?;
        let core = core.clone();
        let token = token.clone();
        tokio::spawn(async move {
            if let Err(e) = serve_pipe(server, core, token).await {
                debug!(error = %e, "IPC client disconnected");
            }
        });
    }
}

#[cfg(windows)]
async fn serve_pipe(
    mut pipe: NamedPipeServer,
    core: Arc<AppCore>,
    token: String,
) -> anyhow::Result<()> {
    let mut hello = vec![0u8; 4];
    pipe.read_exact(&mut hello).await?;
    let len = u32::from_be_bytes(hello.try_into().unwrap()) as usize;
    if len == 0 || len > 1024 * 1024 {
        anyhow::bail!("invalid handshake frame");
    }
    let mut body = vec![0u8; len];
    pipe.read_exact(&mut body).await?;
    let packet = ipc::IpcPacket::decode(body.as_slice())?;
    let accepted = match packet.payload {
        Some(ipc::ipc_packet::Payload::AuthHandshake(h)) => {
            h.protocol_version == PROTOCOL_VERSION && h.token == token
        }
        _ => false,
    };
    let resp = ipc::IpcPacket {
        request_id: packet.request_id,
        payload: Some(ipc::ipc_packet::Payload::AuthHandshakeResp(
            ipc::AuthHandshakeResponse {
                accepted,
                core_version: env!("CARGO_PKG_VERSION").to_string(),
                message: if accepted {
                    "ok".into()
                } else {
                    "IPC handshake rejected".into()
                },
            },
        )),
    };
    pipe.write_all(&frame(&resp)).await?;
    if !accepted {
        anyhow::bail!("handshake rejected");
    }
    serve_stream(&mut pipe, core).await
}

#[cfg(unix)]
async fn run_unix(core: Arc<AppCore>, endpoint: String, token: String) -> anyhow::Result<()> {
    if std::path::Path::new(&endpoint).exists() {
        let _ = std::fs::remove_file(&endpoint);
    }
    if let Some(parent) = std::path::Path::new(&endpoint).parent() {
        std::fs::create_dir_all(parent)?;
    }
    let listener = UnixListener::bind(&endpoint)?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        let _ = std::fs::set_permissions(&endpoint, std::fs::Permissions::from_mode(0o600));
    }
    info!(endpoint = %endpoint, "IPC unix-socket server listening");
    loop {
        let (stream, _) = listener.accept().await?;
        let core = core.clone();
        let token = token.clone();
        tokio::spawn(async move {
            if let Err(e) = serve_unix_stream(stream, core, token).await {
                debug!(error = %e, "IPC client disconnected");
            }
        });
    }
}

#[cfg(unix)]
async fn serve_unix_stream(
    mut stream: UnixStream,
    core: Arc<AppCore>,
    token: String,
) -> anyhow::Result<()> {
    let mut hello = vec![0u8; 4];
    stream.read_exact(&mut hello).await?;
    let len = u32::from_be_bytes(hello.try_into().unwrap()) as usize;
    if len == 0 || len > 1024 * 1024 {
        anyhow::bail!("invalid handshake frame");
    }
    let mut body = vec![0u8; len];
    stream.read_exact(&mut body).await?;
    let packet = ipc::IpcPacket::decode(body.as_slice())?;
    let accepted = match packet.payload {
        Some(ipc::ipc_packet::Payload::AuthHandshake(h)) => {
            h.protocol_version == PROTOCOL_VERSION && h.token == token
        }
        _ => false,
    };
    let resp = ipc::IpcPacket {
        request_id: packet.request_id,
        payload: Some(ipc::ipc_packet::Payload::AuthHandshakeResp(
            ipc::AuthHandshakeResponse {
                accepted,
                core_version: env!("CARGO_PKG_VERSION").to_string(),
                message: if accepted {
                    "ok".into()
                } else {
                    "IPC handshake rejected".into()
                },
            },
        )),
    };
    stream.write_all(&frame(&resp)).await?;
    if !accepted {
        anyhow::bail!("handshake rejected");
    }
    serve_stream(&mut stream, core).await
}

async fn serve_stream<S>(stream: &mut S, core: Arc<AppCore>) -> anyhow::Result<()>
where
    S: AsyncReadExt + AsyncWriteExt + Unpin,
{
    let mut events = core.events.subscribe();
    let started = Instant::now();
    let mut heartbeat = tokio::time::interval(Duration::from_secs(5));
    heartbeat.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
    let mut read_buf = BytesMut::with_capacity(64 * 1024);
    let (resp_tx, mut resp_rx) = mpsc::unbounded_channel::<ipc::IpcPacket>();

    loop {
        while read_buf.len() >= 4 {
            let len = u32::from_be_bytes([read_buf[0], read_buf[1], read_buf[2], read_buf[3]]) as usize;
            if len == 0 || len > MAX_FRAME {
                anyhow::bail!("invalid IPC frame length {len}");
            }
            if read_buf.len() < 4 + len {
                break;
            }
            read_buf.advance(4);
            let body = read_buf.split_to(len);
            let packet = match ipc::IpcPacket::decode(&body[..]) {
                Ok(p) => p,
                Err(_) => {
                    let _ = resp_tx.send(ipc::IpcPacket {
                        request_id: 0,
                        payload: Some(ipc::ipc_packet::Payload::Error(ipc::ErrorResponse {
                            code: 400,
                            message: "malformed protobuf frame".into(),
                        })),
                    });
                    continue;
                }
            };
            let request_id = packet.request_id;
            match packet.payload {
                Some(ipc::ipc_packet::Payload::AppRequest(req)) => {
                    let core_c = core.clone();
                    let tx_c = resp_tx.clone();
                    tokio::spawn(async move {
                        let resp = handle_app_request(&core_c, req).await;
                        let _ = tx_c.send(ipc::IpcPacket {
                            request_id,
                            payload: Some(ipc::ipc_packet::Payload::AppResponse(resp)),
                        });
                    });
                }
                Some(ipc::ipc_packet::Payload::Ping(p)) => {
                    let _ = resp_tx.send(ipc::IpcPacket {
                        request_id,
                        payload: Some(ipc::ipc_packet::Payload::Pong(ipc::PongResponse {
                            client_timestamp_ms: p.client_timestamp_ms,
                            core_timestamp_ms: now_ms(),
                            echo_payload: p.echo_payload,
                        })),
                    });
                }
                Some(ipc::ipc_packet::Payload::Shutdown(_)) => {
                    let _ = resp_tx.send(ipc::IpcPacket {
                        request_id,
                        payload: Some(ipc::ipc_packet::Payload::ShutdownResp(
                            ipc::ShutdownResponse { ok: true },
                        )),
                    });
                    let core_c = core.clone();
                    tokio::spawn(async move {
                        core_c.logout().await;
                    });
                }
                None | Some(_) => {
                    let _ = resp_tx.send(ipc::IpcPacket {
                        request_id,
                        payload: Some(ipc::ipc_packet::Payload::Error(ipc::ErrorResponse {
                            code: 400,
                            message: "unexpected IPC payload".into(),
                        })),
                    });
                }
            }
        }

        tokio::select! {
            _ = heartbeat.tick() => {
                let pkt = ipc::IpcPacket {
                    request_id: 0,
                    payload: Some(ipc::ipc_packet::Payload::Event(ipc::CoreEvent {
                        kind: Some(ipc::core_event::Kind::Heartbeat(ipc::HeartbeatEvent {
                            core_timestamp_ms: now_ms(),
                            uptime_secs: started.elapsed().as_secs(),
                        })),
                    })),
                };
                if stream.write_all(&frame(&pkt)).await.is_err() {
                    break;
                }
            }
            Some(pkt) = resp_rx.recv() => {
                if stream.write_all(&frame(&pkt)).await.is_err() {
                    break;
                }
            }
            event = events.recv() => {
                match event {
                    Ok(ev) => {
                        let pkt = ipc::IpcPacket {
                            request_id: 0,
                            payload: Some(ipc::ipc_packet::Payload::Event(ev)),
                        };
                        if stream.write_all(&frame(&pkt)).await.is_err() {
                            break;
                        }
                    }
                    Err(broadcast::error::RecvError::Lagged(n)) => {
                        warn!(skipped = n, "IPC event subscriber lagged");
                    }
                    Err(broadcast::error::RecvError::Closed) => break,
                }
            }
            read_res = stream.read_buf(&mut read_buf) => {
                match read_res {
                    Ok(0) => break,
                    Ok(_) => {}
                    Err(e) if e.kind() == std::io::ErrorKind::UnexpectedEof => break,
                    Err(e) => return Err(e.into()),
                }
            }
        }
    }
    Ok(())
}

async fn handle_app_request(core: &Arc<AppCore>, req: ipc::AppRequest) -> ipc::AppResponse {
    use ipc::app_request::Op;
    use ipc::app_response::Result as R;

    let Some(op) = req.op else {
        return err_response("empty AppRequest");
    };

    macro_rules! wrap {
        ($expr:expr, |$v:ident| $body:expr) => {
            match $expr {
                Ok($v) => ok_response($body),
                Err(e) => err_response(e.to_string()),
            }
        };
        ($expr:expr, empty) => {
            match $expr {
                Ok(_) => ok_response(R::Empty(ipc::Empty {})),
                Err(e) => err_response(e.to_string()),
            }
        };
    }

    match op {
        Op::GetAppState(_) => ok_response(R::AppState(core.app_state_proto())),
        Op::DiscoverServers(d) => {
            debug!(timeout_ms = d.timeout_ms, "LAN discovery requested");
            let discovered = core.discover_servers(d.timeout_ms).await;
            match &discovered {
                Ok(v) => debug!(count = v.len(), "LAN discovery finished"),
                Err(e) => warn!(error = %e, "LAN discovery failed"),
            }
            wrap!(discovered, |v| R::ServerList(ipc::ServerList { servers: v }))
        }
        Op::SetServer(s) => wrap!(core.set_server_auto(&s.addr, &s.fingerprint).await, empty),
        Op::RegisterAccount(r) => wrap!(
            core.register_account_with_avatar(
                &r.user_id,
                &r.nickname,
                &r.server_addr,
                &r.server_fingerprint,
                &r.password,
                &r.avatar
            )
                .await,
            |v| R::Account(v)
        ),
        Op::Login(l) => wrap!(
            core.login(&l.user_id, &l.password).await,
            |v| R::Account(v)
        ),
        Op::Logout(_) => {
            core.logout().await;
            ok_response(R::Empty(ipc::Empty {}))
        }
        Op::ListDirectory(d) => wrap!(core.list_directory(&d.query).await, |v| R::Contacts(
            ipc::ContactList { contacts: v }
        )),
        Op::AddContact(a) => wrap!(core.add_contact(&a.user_id, &a.nickname).await, |v| R::Contact(v)),
        Op::ListContacts(_) => wrap!(core.list_contacts_refreshed().await, |v| R::Contacts(
            ipc::ContactList { contacts: v }
        )),
        Op::UpdateContact(u) => wrap!(
            core.update_contact(
                &u.peer_id,
                if u.remark.is_empty() { None } else { Some(u.remark.as_str()) },
                Some(u.blocked)
            ),
            empty
        ),
        Op::SafetyNumber(s) => wrap!(core.safety_number(&s.peer_id), |v| R::Safety(v)),
        Op::SetVerified(v) => wrap!(core.set_verified(&v.peer_id, v.verified), empty),
        Op::ListConversations(_) => wrap!(core.list_conversations(), |v| R::Conversations(
            ipc::ConversationList { conversations: v }
        )),
        Op::ListMessages(m) => wrap!(
            core.list_messages(&m.conv_id, m.before_local_id as i64, m.limit),
            |v| R::Messages(ipc::MessageList {
                messages: v.0,
                has_more: v.1,
            })
        ),
        Op::SendText(s) => wrap!(core.send_text(&s).await, |v| R::SendResult(v)),
        Op::MarkRead(m) => wrap!(core.mark_read(&m.conv_id), empty),
        Op::Revoke(r) => wrap!(core.revoke(&r.msg_uuid).await, empty),
        Op::DeleteMessages(d) => wrap!(core.delete_messages(&d.conv_id, &d.msg_uuids), empty),
        Op::DeleteConversation(d) => wrap!(core.delete_conversation(&d.conv_id), empty),
        Op::SetConversationFlags(f) => wrap!(
            core.set_conversation_flags(
                &f.conv_id,
                Some(f.pinned),
                Some(f.muted)
            ),
            empty
        ),
        Op::SaveDraft(d) => wrap!(core.save_draft(&d.conv_id, &d.text), empty),
        Op::CreateGroup(g) => wrap!(
            core.create_group(&g.name, &g.member_ids).await,
            |v| R::Group(v)
        ),
        Op::GroupDetail(g) => wrap!(core.group_detail(&g.group_id), |v| R::Group(v)),
        Op::ListGroups(_) => wrap!(core.list_groups(), |v| R::Groups(ipc::GroupList {
            groups: v
        })),
        Op::UpdateGroup(u) => wrap!(
            core.update_group(
                &u.group_id,
                if u.name.is_empty() { None } else { Some(u.name.as_str()) },
                if u.announcement.is_empty() { None } else { Some(u.announcement.as_str()) },
                if u.my_alias.is_empty() { None } else { Some(u.my_alias.as_str()) },
            )
            .await,
            |v| R::Group(v)
        ),
        Op::GroupMemberOp(g) => wrap!(
            core.group_member_op(&g.group_id, &g.op, &g.member_ids).await,
            |v| R::Group(v)
        ),
        Op::SendAttachment(a) => wrap!(core.send_attachment(&a).await, |v| R::SendResult(v)),
        Op::AttachmentAction(a) => wrap!(
            core.attachment_action(&a.attachment_id, &a.action).await,
            empty
        ),
        Op::SaveAttachment(s) => wrap!(
            core.save_attachment(&s.attachment_id, &s.target_path),
            empty
        ),
        Op::ListAttachments(l) => wrap!(core.list_attachments(&l.conv_id), |v| {
            R::Attachments(ipc::AttachmentList { attachments: v })
        }),
        Op::Search(s) => wrap!(core.search(&s.query), |v| R::SearchResult(v)),
        Op::GetSettings(_) => ok_response(R::Settings(core.settings_proto())),
        Op::SetSettings(s) => wrap!(
            core.set_settings(
                if s.theme.is_empty() { None } else { Some(s.theme.as_str()) },
                Some(s.enter_sends),
                Some(s.close_to_tray),
                Some(s.notifications),
            ),
            |v| R::Settings(v)
        ),
        Op::ExportBackup(e) => {
            let result = if e.full_migration {
                core.export_migration_backup(&e.passphrase, &e.path)
            } else {
                core.export_backup(&e.passphrase, &e.path)
            };
            wrap!(result, empty)
        }
        Op::ImportBackup(i) => wrap!(
            core.import_backup(&i.path, &i.passphrase).await,
            |v| R::Account(v)
        ),
        Op::UploadMigrationBackup(u) => wrap!(
            core.upload_migration_backup(&u.passphrase, u.overwrite).await,
            empty
        ),
        Op::RestoreMigrationBackupFromServer(r) => wrap!(
            core.restore_migration_backup_from_server(
                &r.user_id,
                &r.passphrase,
                &r.server_addr,
                &r.server_fingerprint
            )
            .await,
            |v| R::Account(v)
        ),
        Op::ListContactGroups(_) => ok_response(R::ContactGroups(core.contact_groups())),
        Op::SaveContactGroups(s) => wrap!(
            core.save_contact_groups(s.groups).await,
            |v| R::ContactGroups(v)
        ),
        Op::UpdateProfile(p) => wrap!(
            core.update_profile(&p.nickname, &p.avatar).await,
            |v| R::Account(v)
        ),
    }
}

fn now_ms() -> i64 {
    use std::time::{SystemTime, UNIX_EPOCH};
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}
