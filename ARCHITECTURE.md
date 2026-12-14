# 架构设计

## 1. 总览

LAN WECHAT 采用「瘦 UI + 本地核心 + 盲中继」三层结构。UI 不直接接触网络或私钥；核心守护进程负责身份、密码学、SQLite、附件与中继连接；中继只保存和转发密文。

```
┌────────────────────────────┐        Named Pipe / UDS (0600)        ┌────────────────────────────┐
│  client-qt (Qt 6 Widgets)  │  length-prefixed protobuf + token      │  core-daemon (Rust)        │
│  UI / models / lightbox    │ <────────────────────────────────────> │  identity / ratchet / DB   │
└────────────────────────────┘                                        │  attachments / outbox      │
                                                                      └─────────────┬──────────────┘
                                                                                    │ TLS 1.3 + WebSocket
                                                                                    │ X3DH / Double Ratchet
                                                                                    ▼
                                                                      ┌────────────────────────────┐
                                                                      │  relay-server (Rust)       │
                                                                      │  auth, prekeys, ciphertext │
                                                                      │  offline queue, blob store │
                                                                      └────────────────────────────┘
```

### Crate 职责

| Crate | 职责 |
| --- | --- |
| `shared-proto` | `ipc.proto` / `relay.proto`，`prost` 生成类型；4 字节大端长度前缀帧；协议版本 2。 |
| `crypto-e2ee` | Ed25519 签名身份 + X25519 DH 身份绑定；X3DH；Double Ratchet；Sender Keys 与签名群状态；分块 ChaCha20-Poly1305；60 位安全码。 |
| `core-daemon` | 账号/联系人/会话/消息/附件/群状态持久化；中继 WebSocket；IPC Server；离线 outbox；附件调度；搜索；备份。 |
| `relay-server` | rustls 自签名 TLS；WebSocket 挑战-响应登录；PreKey 托管；在线投递与离线队列；Blob 分片；目录查询；Presence。 |
| `client-qt` | Qt 6 Widgets 界面；零外部依赖的 C++20 Protobuf wire 编解码；IPC 子进程管理；灯箱/截屏/标注。 |

## 2. 身份与密码学

### 2.1 身份

- 每个账号生成 Ed25519 签名密钥与 X25519 DH 密钥，并用 Ed25519 对 DH 公钥做绑定签名，防止替换。
- Signed PreKey 由身份签名；一次性 PreKey 批量上传，取用后由服务端删除。
- 安全码由双方身份公钥排序后哈希为 60 位十进制数字；界面显示数字与 QR（`qrcodegen`），可标记「已验证」。

### 2.2 单聊：X3DH + Double Ratchet

1. 发起方拉取对方 PreKey Bundle，执行 X3DH，得到初始根密钥与关联数据。
2. 首条消息携带 `PreKeyHeader`（发送方身份 DH 公钥、临时公钥、SPK/OPK ID）。
3. 双方进入 Double Ratchet：每条消息派生新的消息密钥与链密钥，DH 轮换推进根密钥。
4. 消息明文为 `ContentPayload` JSON，包含文本、引用、@、附件描述与时间；AEAD 的 AAD 绑定 `msg_uuid`。
5. 解密失败不写入消息；重复 UUID 幂等丢弃。

### 2.3 群聊：Sender Keys + 签名 epoch

- 群主创建群时生成群 ID，维护 `GroupState`：成员、角色、epoch、签名链。
- 每个成员拥有自己的 Sender Key；群消息用发送者当前 epoch 的 Sender Key 加密。
- 成员变更（加入/移出/退出/解散）使 epoch 递增；群主生成新 Sender Key 并通过已建立的 1:1 加密通道分发。
- 被移出成员不持有新 epoch 密钥，无法解密后续群消息；已下载的旧消息仍在其本地。
- 群状态以签名链形式同步，接收方校验前驱哈希与签名，拒绝回滚。

### 2.4 附件

- 每个附件生成随机 32 字节 `file_key` 和 12 字节 `base_nonce`，随消息体经 ratchet 加密传输。
- 文件按 1 MiB 明文分块；每块 ChaCha20-Poly1305，nonce = `base_nonce XOR chunk_index`。
- AAD = `file_uuid || chunk_index || total_size || is_last`，防止块重排、截断与跨文件替换。
- 上传前计算整文件 SHA-256；接收端下载完写入 `.part`，校验后原子 rename。
- 中继按 `upload_id` 保存密文块，`init` 返回 `existing_chunks`；客户端以服务端确认的块位图续传，避免「本地以为已传、服务端其实没有」的漏洞。

## 3. 中继协议

`relay.proto` 的 `ServerEnvelope` 在一个 WebSocket 连接上承载：

- `AuthChallenge` / `AuthResponse` / `AuthResult`：nonce + 时间戳，客户端用 Ed25519 签名；成功后发 session token。
- `PreKeyUpload` / `PreKeyFetchReq` / `PreKeyFetchResp`：预密钥托管与一次性预密钥消费。
- `SendCipherMessage`：目标为 direct/group，携带密文、UUID、epoch 与时间戳。
- `DeliverCipherMessage` + `DeliveryAck`：在线投递；离线时写入队列，登录后按序补发并等待 ACK。
- `GroupStateSync` / `GroupStateFetch*`：群状态签名链同步。
- `PresenceQuery*`：批量查询在线用户；核心侧缓存并在连接/联系人变化时刷新。
- `RevokeSignal`：撤回广播。发送方在本地撤回后用身份私钥签名 `lanwechat.revoke.v1\n{msg_uuid}\n{target_id}\n{revoked_at_ms}`，中继验签后按 direct/group 扇出；离线接收方进入 `revoke_queue`，重连后在离线消息之后补发并即时出队。撤回不再只依赖双方本地状态。

中继的 HTTP 面：

- `POST /api/v1/register`：注册用户与 PreKey。
- `GET /api/v1/directory?q=`：`lan_visible` 模式下按 ID/昵称搜索。
- `POST /api/v1/blobs/init`、`PUT /chunks/{i}`、`POST /complete`、`GET /blobs/{id}`：盲 Blob 分片。
- `DELETE /api/v1/blobs/{id}`：撤回时清除密文。请求必须带 `X-User-Id`、`X-Timestamp`、`X-Signature`（Ed25519 签名 `lanwechat.delete-blob.v1\n{blob_id}\n{ts}`，时间窗 ±5 分钟），且只有原上传者可删；成功后整目录删除并移除数据库记录。
- 中继数据库只存用户公钥、密文块、离线密文与最小元数据；测试会扫描数据目录确认无明文。

## 4. 本地核心

### 4.1 IPC

- Windows Named Pipe `\\.\pipe\lanwechat-core-v1`；Linux UDS，权限 `0600`。
- UI 启动核心子进程，通过 stdin 注入 256-bit 随机 token；首帧 `AuthHandshakeRequest` 校验 token 与协议版本。
- 所有请求 `AppRequest` 带 `request_id`，响应 `AppResponse` 对应；事件 `CoreEvent` 异步推送（连接状态、消息新增/更新、传输进度、身份密钥变更等）。
- 核心退出时 UI 可发送 `Shutdown`；异常退出由 UI 重启并重新握手。

### 4.2 SQLite 表

`account_meta`、`profiles`、`contacts`、`conversations`、`messages`、`attachments`、`ratchet_sessions`、`group_states`、`group_prefs`、`my_sender_keys`、`peer_sender_keys`、`outbox`、`pending_group_inbox`、`settings`，以及 FTS5 虚表 `messages_fts(tokens, unicode61)`。

- 消息正文 `content_json` 在写入前用本地密钥 AEAD 加密；附件密钥同样加密存储。
- FTS5 的中文支持：对文本做字符 trigram，哈希为固定长度 token 后写入 `tokens`，查询时对 query 做同样变换后 `MATCH`，避免依赖外部分词器。
- `outbox` 保存未送达密文；连接恢复后按序重发。
- `pending_group_inbox` 缓存群密钥尚未就绪时到达的密文，密钥就绪后重放。

### 4.3 附件状态机

```
Pending → Active → Completed
              ├→ Paused → Active（resume）
              ├→ Cancelled
              └→ Failed → Active（retry）
```

- 暂停/取消只更新数据库状态；上传/下载循环在块边界观察状态并退出。
- 重启后 `resume_transfers` 仅自动恢复 `Pending/Active/空`；`Paused/Cancelled/Failed` 交给用户显式操作。
- 传输进度以数据库最新 `transferred_bytes` 为准，避免暂停事件回退。
- 大文件测试覆盖 128 MiB 中途暂停、恢复与 SHA-256 一致性。

## 5. Qt 客户端

### 5.1 结构

- `IpcClient`：`QProcess` 启动核心、握手、请求队列、事件分发。
- `MainWindow`：导航（聊天/通讯录/文件/设置）、会话列表、联系人详情、群信息、搜索、备份。
- `ChatPanel` / `MessageListView` / `MessageItemDelegate`：消息分页、气泡布局、右键菜单、附件点击、拖拽。
- `ChatInputPanel`：文本、表情、图片粘贴、文件、截图、草稿、引用条。
- `ImageViewer` / `ImageCanvas`：全屏灯箱，fit/缩放/平移/旋转/1:1/左右切换/复制/另存。
- `ScreenCapture`：全屏框选 + 矩形/画笔/马赛克/箭头标注，输出 PNG 后走附件发送。
- `SafetyDialog`、`GroupCreateDialog`：安全码与建群。

### 5.2 视觉规范

遵循 Apple HIG 的层级、留白与克制用色，但不照搬 macOS 原生控件：

- 8 pt 基础间距体系，卡片 12–16 px 圆角，气泡 10–18 px 圆角；
- 主色 `#07C160`，危险操作 `#FF3B30`，警告 `#FF9F0A`；浅/深双主题通过 token 切换；
- 字体层级：28 px 页面标题、20 px 区块标题、13–14 px 正文、11 px 辅助信息；
- 阴影只用于浮层（登录卡、菜单、灯箱），列表与气泡不使用重阴影；
- 所有可点击图标提供 tooltip；空状态给出下一步动作；
- 灯箱使用深色沉浸背景，工具按钮保持 44 px 热区与键盘快捷键。

## 6. 威胁模型

**防护目标**

- 中继或局域网被动监听者无法读取消息/文件内容。
- 被移出群成员无法解密新 epoch 消息。
- 本地磁盘上的消息正文、附件密钥不以明文落盘；身份私钥受 OS 凭据保护。
- 重放、块重排、截断与跨文件替换被 AEAD/AAD/幂等 UUID 阻止。

**不在范围**

- 元数据隐私（谁在何时与谁通信、消息大小/频率）。
- 已被完全控制的终端（键盘记录、内存抓取、恶意 root）。
- 中继被主动攻陷后伪造在线状态或丢弃消息（可用性）。
- 首次信任阶段中间人（需通过安全码/QR 人工核对）。

## 7. 已知限制

- Windows 未启用 SQLCipher；使用 DPAPI + 应用层 AEAD，详见 README。
- 被移出成员的本地群状态不会收到服务端回推，成员人数可能滞后。
- 撤回只能清除中继上的密文；对方已下载到本地的明文无法回收。时间窗：文本 2 分钟，图片/文件 3 小时（从消息创建时刻起算，覆盖大文件上传耗时）。
- Linux 图形界面未在本机做双端人工验收；构建、打包脚本与 CI 矩阵已提供。
