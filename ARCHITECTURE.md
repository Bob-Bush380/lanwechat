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
- 安全码由双方身份公钥排序后哈希为 60 位十进制数字；该功能对用户透明，不提供界面展示、导出或 QR 核验入口。

### 2.2 单聊：X3DH + Double Ratchet

1. 发起方拉取对方 PreKey Bundle，执行 X3DH，得到初始根密钥与关联数据。
2. 首条消息携带 `PreKeyHeader`（发送方身份 DH 公钥、临时公钥、SPK/OPK ID）。
3. 双方进入 Double Ratchet：每条消息派生新的消息密钥与链密钥，DH 轮换推进根密钥。
4. 消息明文为 `ContentPayload` JSON，包含文本、引用、@、附件描述与时间；AEAD 的 AAD 绑定 `msg_uuid`。
5. 解密失败不写入消息；重复 UUID 幂等丢弃。

### 2.3 群聊：Sender Keys + 签名 epoch

- 群主创建群时生成群 ID，维护 `GroupState`：成员、角色、epoch、签名链。
- 每个成员拥有自己的 Sender Key；群消息用发送者当前 epoch 的 Sender Key 加密；`SenderKeyState` 同时保存 epoch 初始链密钥，收到 `request_sender_key` 时分发初始根而非当前已推进状态，保证暂存/乱序消息可解密；过期的 SenderKey 分发与低于当前 epoch 的密钥分发会被忽略。
- 成员变更（加入/移出/退出）使 epoch 递增；群主或管理员签发新状态，成员在首次发送新 epoch 消息时生成并分发新的 Sender Key。
- 被移出成员不持有新 epoch 密钥，无法解密后续群消息；中继会把新 `GroupState` 推给新旧成员并集，离线被移出者登录后补发通知并清除本地群。
- 群状态以签名链形式同步，接收方校验前驱哈希与签名，拒绝回滚；重连时对每个群拉取状态链补齐落后 epoch，收到 epoch 超前的群消息时先补链再重试解密。
- 群主解散群聊：客户端发送带 Ed25519 签名的 `DissolveGroupReq`，中继校验群主身份与签名后删除群状态/历史/路由成员，并向在线成员推送、向离线成员排队 `GroupDissolved`；成员校验群主签名后清除本地群。群主不能直接"退出群聊"（需解散）；管理员不能移除群主或其他管理员；主动退群者在本地记录 tombstone 防止中继状态更新前群聊复活。
- 消息撤回功能已移除：客户端不提供撤回入口，核心拒绝撤回请求并忽略旧客户端发来的撤回控制载荷/撤销广播。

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
- `GroupStateSync` / `GroupStateFetch*`：群状态签名链同步。中继校验签名链后保存，向"旧成员 ∪ 新成员"扇出；对离线被移出成员写入 `group_notice_queue`，登录后补发。
- `DissolveGroupReq` / `GroupDissolved`：群主解散群聊。请求签名串 `lanwechat.dissolve-group.v1\n{group_id}\n{timestamp_ms}`，中继校验群主角色与 ±5 分钟时间窗后删除群记录/历史/路由，并向所有成员投递 `GroupDissolved`（离线写入 `group_dissolve_queue`）；客户端校验签名来自当前群主后清除本地群。
- `PresenceQuery*`：批量查询在线用户；核心侧缓存并在连接/联系人变化时刷新。
- 撤回广播 `RevokeSignal` 已移除。

中继的 HTTP 面：

- `GET /api/v1/health`：服务名、证书指纹与 Blob 限制。
- `POST /api/v1/register`：注册用户与 PreKey。
- `POST /api/v1/profile`：更新昵称/头像/自选分组；请求带 `timestamp_ms` 与 Ed25519 签名（`lanwechat.update-profile.v1\n{user_id}\n{timestamp_ms}\n{display_name}\n{avatar}\n{group}`，时间窗 ±5 分钟），成功后写入用户表（`profile_group` 列）并在 WS 上向所有在线用户广播 `ProfileUpdated`。
- `GET /api/v1/directory?q=`：`lan_visible` 模式下按 ID/昵称搜索；返回 `user_id/display_name/avatar/ik_sign_pub_hex/group`，供客户端自动发现同一中继用户及同步其自选分组。
- `POST /api/v1/blobs/init`、`PUT /chunks/{i}`、`POST /complete`、`GET /blobs/{id}`：盲 Blob 分片；`init` 传入 `upload_id` 可恢复并返回 `existing_chunks`，下载支持 `Range`。
- `DELETE /api/v1/blobs/{id}`：上传者签名删除自己的密文 Blob（当前客户端不再主动调用，接口保留）。请求必须带 `X-User-Id`、`X-Timestamp`、`X-Signature`（Ed25519 签名 `lanwechat.delete-blob.v1\n{blob_id}\n{ts}`，时间窗 ±5 分钟），且只有原上传者可删；成功后整目录删除并移除数据库记录。
- 鉴权边界：`init/chunks/complete/download` 不走签名或会话校验，仅凭随机的 `upload_id/blob_id`；`DELETE` 与 `/profile` 需 Ed25519 签名。纯内网部署场景下当前保持现状。
- 中继数据库只存用户公钥、密文块、离线密文与最小元数据；测试会扫描数据目录确认无明文。

## 4. 本地核心

### 4.1 IPC

- Windows Named Pipe `\\.\pipe\lanwechat-core-v1`；Linux UDS，权限 `0600`。
- 核心启动时在 `<data_dir>/ipc.token` 生成/读取 256-bit 随机 token（Unix `0600`，Windows 依赖数据目录 ACL）；UI 读取该文件并在连接后首帧 `AuthHandshakeRequest` 校验 token 与协议版本（协议版本 2）。UI 找不到核心时用 `--data-dir` / `--ipc-endpoint` 参数拉起 `wechat-core`。
- 所有请求 `AppRequest` 带 `request_id`，响应 `AppResponse` 对应；事件 `CoreEvent` 异步推送（连接状态、消息新增/更新、传输进度、联系人/群/分组变更、Toast、LoggedOut 等）。
- 核心退出时 UI 可发送 `Shutdown`；异常退出由 UI 重启并重新握手。

### 4.1.1 账号目录与保险库

- 数据按账号隔离：`<data_dir>/<uid>/{chat_data,chat_files}`，`active_account` 记录当前账号；`migrate_legacy_root_layout` 负责旧根目录布局迁移。
- `chat_data/vault.key` 保存本地数据库字段加密密钥：Windows 用 DPAPI，Linux 为 `0600` 随机密钥文件，设置 `LANWECHAT_VAULT_PASSPHRASE` 时改为 PBKDF2-HMAC-SHA256（200,000 轮）+ salt 派生。
- 登录口令只做本机校验（salt + 80,000 轮 SHA-256），不参与中继认证。

### 4.2 SQLite 表

`account_meta`、`profiles`、`contacts`、`conversations`、`messages`、`attachments`、`ratchet_sessions`、`group_states`、`group_prefs`、`my_sender_keys`、`peer_sender_keys`、`outbox`、`pending_group_inbox`、`settings`，以及 FTS5 虚表 `messages_fts(tokens, unicode61)`。

- 消息正文 `content_json` 在写入前用本地密钥 AEAD 加密；附件密钥同样加密存储。
- FTS5 的中文支持：对文本做字符 trigram，哈希为固定长度 token 后写入 `tokens`，查询时对 query 做同样变换后 `MATCH`，避免依赖外部分词器。
- `outbox` 保存未送达密文；连接恢复后按序重发。
- `pending_group_inbox` 缓存群密钥尚未就绪时到达的密文，密钥就绪后重放。
- 联系人（`contacts.profile_group`）保存每个好友自己设置的分组，来源于目录同步与 `ProfileUpdated`；`contact_groups` 不再使用共享快照，而是由各联系人的 `profile_group` 派生，客户端只能修改自己的分组，`SaveContactGroups` 会忽略对好友分组的改动。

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

- `IpcClient`：`QProcess` 启动核心、读取 `ipc.token` 握手、请求队列、事件分发。
- `MainWindow`：无边框窗口与启动 Splash（应用名「邻犀」）；导航（聊天/通讯录/文件/设置）、会话列表、联系人详情、群信息、全局搜索浮层 `SearchOverlay`（全部/联系人/群聊/聊天记录/文件，防抖与跳转定位）、个人资料与头像编辑（16 款预设 + 上传 + 恢复默认 + 自己设置的分组）、系统托盘、备份导入导出。
- 全局连接状态横幅位于导航栏右侧顶部，所有页面共享；断线/连接中/连接失败时显示，恢复后隐藏。来新消息且窗口未激活时通过 Windows `FlashWindowEx` 闪烁任务栏图标、托盘图标红点闪烁并弹出系统通知；窗口激活后停止闪烁。联系人离线状态由核心周期性 `PresenceQuery` 同步到 `ui_common` 的在线表，`renderAvatar`/`AvatarWidget` 对离线用户自动灰度渲染。
- 弹窗统一使用 `ui_common` 的中文按钮封装（确定/取消），不再依赖 Qt 默认未翻译的 QInputDialog/QMessageBox 按钮。
- `ChatPanel` / `MessageListView` / `MessageItemDelegate`：消息分页、气泡布局、右键菜单（复制/回复/附件/传输控制/删除）、附件点击、拖拽；群聊发送时检测 `@昵称` 与 `@所有人` 提及；不提供消息撤回或重新编辑入口。
- `ChatInputPanel`：文本、Emoji、图片粘贴、文件暂存区、截图、草稿、引用条、附件拖拽确认。
- `ImageViewer` / `ImageCanvas`：全屏灯箱，fit/缩放/平移/旋转/1:1/左右切换/复制/另存；内置编辑（画笔/矩形/箭头/马赛克/文字/撤销/调色）、OCR（Windows WinRT OCR 或 Linux Tesseract，支持图上划选复制）、打印预览与导出 PDF（`PrintPreviewDialog`）、转发到任意会话与定位原消息。
- `ScreenCapture`：全屏框选 + 矩形/画笔/马赛克/箭头标注，输出 PNG 后暂存到输入区。
- `ChatFilesWidget` / `ChatFilesDialog`：全部/文件/图片筛选、文件名搜索、打开/另存为/定位到聊天记录。
- `GroupCreateDialog`：建群选人弹窗；安全码界面（原 `SafetyDialog` 与 QR）已移除，对用户透明。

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
- 首次信任阶段中间人（不提供安全码展示核验界面，依赖 TOFU 与局域网信任环境）。

## 7. 已知限制

- Windows 未启用 SQLCipher；使用 DPAPI + 应用层 AEAD，详见 README。
- 不再提供消息撤回功能；已发送消息仅支持本地删除。
- Linux 图形界面未在本机做双端人工验收；构建、打包脚本与 CI 矩阵已提供。
- Blob HTTP 接口（`init/chunks/complete/download`）未做签名/会话校验，仅凭随机 `upload_id/blob_id` 访问；`DELETE` 与 `/profile` 才有 Ed25519 签名。纯内网场景按现状接受。
- `POST /api/v1/register` 无身份证明，存量账号存在被重放修改昵称/头像或注入 OPK 的理论风险（纯内网场景风险较低，待决定是否加签）。
- `DoubleRatchetSession::prune_skipped_keys` 目前无调用点，跳过的消息密钥不会自动过期。
- IPC Token 通过 `<data_dir>/ipc.token` 文件传递而非 stdin 注入。
