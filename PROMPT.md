# 高保真仿微信端到端加密局域网聊天工具 — 完整工程级开发提示词

> 本提示词可直接作为 AI 编程助手（如 Antigravity / Claude Code / Cursor 等）的系统级架构指令与分阶段开发规范使用。建议按第 9 节的里程碑分阶段推进开发，每完成一个里程碑均通过编译与验收测试后再进入下一阶段。

---

## 0. 角色定位与最高工程准则

请你作为一名**首席系统架构师、密码学工程专家与跨平台桌面端开发工程师**，从零开始设计并实现一款**高保真仿微信桌面端风格的端到端加密（E2EE）局域网聊天工具**。

在开发全程中，你必须严格遵守以下不可违背的工程铁律：

1. **禁止偷懒与伪实现（Zero Mock / Zero Placeholder）**：严禁使用明文假装加密、严禁使用固定硬编码密钥、严禁用 `sleep` 模拟网络传输、严禁用 `TODO` 跳过关键状态机逻辑。
2. **盲中继零信任原则（Zero-Knowledge Relay）**：局域网服务端仅作为“盲中继与密文暂存节点”，服务端不得接触任何消息明文、文件明文、图片明文、用户私钥、会话对称密钥或群密钥。
3. **高保真工程化 UI 原则**：前端使用 **C++20 + Qt 6 Widgets**（禁止使用 QML/Qt Quick），消息列表必须采用 **`QListView` + 自定义 `QAbstractListModel` + `QStyledItemDelegate` 虚拟化渲染**，严禁使用 `QScrollArea` 堆砌大量 `QWidget` 气泡导致内存暴涨与滚动卡顿。
4. **多平台原生兼容原则**：所有路径处理、线程模型、IPC、窗口拖拽、字体与 DPI 缩放、加密库链接必须原生兼容 **Windows x86_64**、**Linux x86_64** 与 **Linux ARM64 (`aarch64`)**（包含无 GPU 硬件加速的桌面环境如树莓派、银河麒麟、统信 UOS 等）。
5. **代码质量与可测试性**：保持模块职责单一，所有加密协议状态机、分片传输状态机与数据访问层必须配备完善的单元测试与集成测试。

---

## 1. 项目全景与核心需求边界

### 1.1 产品定位
打造一款可部署于企业内网、研发实验室、离线/半离线办公网络的**安全局域网即时通讯系统**，界面与交互体验高度还原微信桌面端（PC 微信 3.9/4.0 经典三栏风格），支持单聊、群聊、图片收发与灯箱预览、大文件分片断点续传，并通过完整 Signal 风格协议保障全链路端到端加密。

### 1.2 核心功能清单
- **账号与局域网接入**：
  - 服务端地址支持 **mDNS/UDP 自动发现局域网服务端**（开箱即用）与 **手动填写 `IP:Port` + 证书指纹核验（TOFU）**（支持跨网段）。
  - 注册/登录采用本地非对称密钥身份体系（服务端仅验证签名凭证，不存明文密码与私钥）。
  - 身份模型明确为：**单主设备活跃身份 + 加密密钥备份恢复文件/助记词换机迁移**（协议字段保留 `device_id` 以备未来扩展，但 v1.0 禁止多设备并发登录同一账号，从根本上避免 Double Ratchet 状态分叉）。
- **单聊与群聊（E2EE）**：
  - 文本消息、Emoji 表情、图片消息、文件消息。
  - 引用回复（点击引用条跳转原消息并高亮闪烁）、消息撤回（2 分钟内可撤回，且己方支持“重新编辑”）、消息转发（单条转发 / 多选逐条转发）、多选删除、本地删除。
  - 群聊支持：创建群聊、邀请入群、移除成员、主动退群、解散群聊（群主）、修改群名称、修改群公告、修改我的本群昵称、`@成员`（输入 `@` 弹出成员列表浮层，收到 `@我` 时会话列表高亮红字提醒）、置顶会话、消息免打扰。
- **图片与文件传输（E2EE + 断点续传）**：
  - 支持点击按钮选择、粘贴板直接粘贴图片/文件、拖拽文件或图片到聊天窗口直接发送、内置全屏跨平台截屏工具。
  - 图片自动在本地生成加密缩略图，聊天气泡内按比例裁剪圆角显示；点击打开独立**图片查看器灯箱**（缩放、平移、旋转、上一张/下一张、复制、另存为）。
  - 大文件采用**分块流式 AEAD 加密 + 分片上传/下载 + 断点续传**；气泡展示文件类型图标、文件名、大小、传输进度条、暂停/继续/取消、打开文件/打开所在文件夹/另存为。
- **仿微信交互与系统能力**：
  - 全局搜索（Ctrl+F）：搜索联系人、群聊与本地已解密的聊天记录关键词并跳转定位。
  - 安全码核验：支持查看自己与对方的 60 位数字安全码及二维码，支持手工标记“已验证”；当对方身份密钥变更时在聊天流弹出微信风格灰色系统提醒。
  - 深色/浅色双主题切换（跟随系统或手动切换）。
  - 系统托盘常驻、未读总数红点/数字角标、桌面系统弹窗通知（点击直达对应会话）。

---

## 2. 整体技术架构与进程模型

### 2.1 三段式物理部署与进程拓扑

系统由三个核心运行时组件构成，严格解耦 UI 渲染、核心逻辑/密码学与网络中继：

```text
+-------------------------------------------------------------------+
| 桌面客户端主机 (Windows x86_64 / Linux x86_64 / Linux aarch64)      |
|                                                                   |
|  +---------------------------+     本地 IPC (QLocalSocket)         |
|  |   Qt 6 Widgets 前端 UI     | <===============================> |
|  |   (C++20, QSS + Delegate) |   UDS (Linux) / NamedPipe (Win)    |
|  +---------------------------+   4B Length-Prefix + Protobuf      |
|        | (启动时拉起并注入Token)  (大文件/图片仅传本地受控缓存路径)    |
|        v                                                          |
|  +-------------------------------------------------------------+  |
|  |   Rust Core Daemon (`wechat-core`)                          |  |
|  |   - Signal E2EE 引擎 (X3DH / Double Ratchet / Sender Keys)  |  |
|  |   - 分块文件加解密与断点续传调度器                           |  |
|  |   - 本地 SQLCipher 加密数据库 & 缩略图本地加密缓存           |  |
|  |   - mDNS 发现器 & 网络传输客户端 (TLS 1.3 WebSocket / HTTPS)|  |
|  +-------------------------------------------------------------+  |
+-------------------------------------------------------------------+
                                  |
                                  | 局域网 TLS 1.3 (TOFU 证书指纹校验)
                                  | - WebSocket 实时信令 & 密文包
                                  | - HTTPS 流式分片密文 Blob 接口
                                  v
+-------------------------------------------------------------------+
| 局域网服务端主机 (Windows x86_64 / Linux x86_64 / Linux aarch64)    |
|  +-------------------------------------------------------------+  |
|  |   Rust Blind Relay Server (`wechat-server`)                 |  |
|  |   - mDNS 服务广播 (_lanwechat._tcp.local.)                   |  |
|  |   - 挑战-响应身份鉴权与在线路由表                             |  |
|  |   - PreKey Bundle 托管 (IK / SPK / OPKs)                    |  |
|  |   - 离线密文队列暂存与 ACK 投递                              |  |
|  |   - 密文 Blob 分片临时托管与过期/签收清理                     |  |
|  |   - 群组盲路由索引 (校验管理员签名 Epoch)                     |  |
|  +-------------------------------------------------------------+  |
+-------------------------------------------------------------------+
```

### 2.2 建议 Monorepo 目录结构

```text
rust-wechat/
├── Cargo.toml                     # Rust Workspace 定义
├── crates/
│   ├── shared-proto/              # Protobuf (.proto) 定义、自动生成的 Rust 代码与跨端错误码
│   ├── crypto-e2ee/               # 纯密码学与状态机库（X3DH, Double Ratchet, Sender Keys, 分块 AEAD, 安全码）
│   ├── core-daemon/               # 客户端 Rust Core 守护进程（IPC Server, SQLCipher, 网络客户端, 传输管理器）
│   └── relay-server/              # 局域网盲中继服务端二进制（mDNS, Axum WebSocket/HTTP, SQLite 元数据, Blob 存储）
├── client-qt/
│   ├── CMakeLists.txt             # C++20 + Qt 6 Widgets + Protobuf 构建脚本
│   ├── assets/                    # 图标 SVG/PNG、内置 Emoji 资源、QSS 浅色/深色样式表、字体配置
│   └── src/
│       ├── main.cpp               # 启动 Rust Core 子进程、IPC 握手、单实例锁、高 DPI 与软渲染兜底
│       ├── ipc/                   # QLocalSocket 客户端、帧编解码、异步 Request/Event 分发
│       ├── models/                # SessionListModel, ContactListModel, MessageListModel, SearchModel
│       ├── delegates/             # 高度缓存气泡渲染 Delegate、会话列表 Delegate、九宫格群头像生成器
│       ├── widgets/               # 无边框主窗口、左导航栏、三栏容器、输入区、@浮层、Emoji 面板、托盘
│       ├── windows/               # 登录/配置窗口、图片灯箱查看器、跨平台截屏遮罩窗、安全码核验窗、聊天详情抽屉
│       └── theme/                 # ThemeManager (Light/Dark QSS & Palette Token 管理)
├── scripts/                       # 多平台构建脚本、Protobuf 生成脚本、测试工具
├── deploy/                        # systemd service, Dockerfile (multi-arch), InnoSetup / AppImage 配置
└── tests/                         # 端到端集成测试与密码学测试向量
```

---

## 3. 强制技术栈与避坑规范

### 3.1 Rust 后端选型（Workspace 统一锁版本）
- **异步运行时**：`tokio` (full)
- **服务端 Web & WebSocket**：`axum` + `tokio-tungstenite` + `tokio-rustls` + `rustls`（禁止引入系统 OpenSSL 动态库做 TLS 传输，统一用纯 Rust `rustls` 消除多平台 libssl 差异）
- **客户端网络传输**：`tokio-tungstenite` (with `rustls`) + `reqwest` (with `rustls-tls`，禁用 `native-tls`)
- **密码学原语（全纯 Rust Audited RustCrypto 生态）**：
  - `x25519-dalek` (X25519 DH)
  - `ed25519-dalek` (Ed25519 签名)
  - `chacha20poly1305` (AEAD 主加密，在无 AES-NI 的 ARM64 设备上性能稳定且恒定时间防侧信道)
  - `aes-gcm`（可选或兼容）
  - `hkdf` + `sha2` + `hmac`（密钥派生与校验）
  - `rand_core` / `rand` (CSPRNG)
  - `zeroize`（所有密钥结构体必须实现 `Zeroize` + `ZeroizeOnDrop`）
- **协议序列化**：`prost` + `prost-build`（Protobuf 3，保证 Rust 与 C++ 强类型契约）
- **本地加密数据库**：`rusqlite`（启用 `bundled-sqlcipher-vendored-openssl` 或通过统一构建脚本配置静态 SQLCipher；服务端可使用 `rusqlite` `bundled` 普通 SQLite，因为服务端仅存盲密文）
- **局域网发现**：`mdns-sd`（纯 Rust mDNS 服务发布与浏览）
- **日志与脱敏**：`tracing` + `tracing-subscriber`（严禁打印密钥、Token、消息明文、文件名明文到日志）

### 3.2 Qt 前端选型与强制禁令
- **语言与框架**：C++20 + **Qt 6.5+**（使用 `Qt6::Core`, `Qt6::Gui`, `Qt6::Widgets`, `Qt6::Network`, `Qt6::Svg`）
- **IPC 序列化**：`protobuf` (`libprotobuf` + `protoc` 生成 C++ 类，推荐通过 `vcpkg` 或 Linux 系统包统一锁定与 Rust `prost` 兼容的 `.proto` proto3 语法，或使用 `Qt6::Protobuf`；若需零外部 C++ 库依赖，亦可评估手写精简帧+`protoc` 静态编译)；**禁止使用 C++ gRPC (`grpc++`)**（因为 gRPC C++ 在 Windows + Linux ARM64 交叉编译链极其脆弱且体积庞大）。
- **UI 渲染强约束**：
  - **禁止使用 QML / Qt Quick**，全量使用 `QWidget` + `QPainter` + `QSS`。
  - 消息流必须用 `QListView` + `QAbstractListModel` + `QStyledItemDelegate`（维护每条消息按当前 viewport 宽度缓存的布局 `QSize` 与富文本 `QTextDocument` 缓存），保证 10,000+ 条消息在 ARM64 上滚动依然维持 60 FPS。
  - **无 GPU 硬件加速 ARM Linux 兜底**：纯 Widgets 依托软件光栅化（`QRasterWindow` / `QPainter`）天然稳定，严禁在普通组件中强依赖 `QOpenGLWidget` 或 WebEngine。

---

## 4. 端到端加密（E2EE）与安全架构详规

必须严格在 `crates/crypto-e2ee` 中独立实现并附带完整测试向量，不依赖外部难以交叉编译的 C/C++ Signal 库。

### 4.1 身份与登录认证（无明文密码泄露）
1. **本地长期身份密钥生成（注册时）**：
   - 生成 Ed25519 身份签名密钥对 `(IK_sign_pub, IK_sign_priv)`。
   - 生成 X25519 身份 DH 密钥对 `(IK_dh_pub, IK_dh_priv)`（或与 Ed25519 关联绑定：由 `IK_sign_priv` 对 `IK_dh_pub` 签名形成 `IdentityBinding`，防止身份公钥替换攻击）。
   - 生成主恢复密钥助记词（BIP-39 风格 12/24 词或加密导出文件 `.wxkey`，供换机恢复）。
2. **注册与登录挑战-响应**：
   - 注册：客户端向服务端提交 `user_id`（用户自选账号名）、`IdentityBundle`（`IK_sign_pub`, `IK_dh_pub`, `IdentityBinding`）及初始化的 `SignedPreKey (SPK)` 和一批 `OneTimePreKeys (OPK_1..N)`。
   - 登录：服务端下发一次性随机 `Nonce`（含时间戳与服务端指纹），客户端用 `IK_sign_priv` 对其签名返回，服务端验签通过后签发短期 Session JWT/Token。
   - **单主设备互斥**：同一 `user_id` 新客户端登录时（或换机恢复导入密钥后），旧在线连接被服务端踢出并提示“已在其他设备登录”。
3. **昵称、头像与局域网好友发现机制**：
   - 客户端的个人昵称与头像图片加密后封装在 Profile Payload 中（通过好友间共享的 `ProfileKey` 加密同步），尽量降低服务端可识别的元数据泄露。
   - **好友添加与发现**：支持通过精确 `user_id` 搜索或交换个人名片二维码添加好友（发送签名好友申请 -> 对方同意并建立 X3DH 会话）；同时允许服务端管理员通过配置项开启“局域网内部目录索引”（仅展示 `user_id`、公开显示名与公钥指纹，方便办公内网快速找人）。

### 4.2 单聊 E2EE：X3DH + Double Ratchet
1. **X3DH（扩展三重 Diffie-Hellman）异步会话初始化**：
   - Alice 首次给离线或未建链的 Bob 发消息时，向盲中继拉取 Bob 的 `PreKeyBundle`：`{ IK_sign_pub, IK_dh_pub, IdentityBinding, SPK_pub, SPK_sig, optional OPK_pub, OPK_id }`。
   - Alice 必须先验证 `IdentityBinding` 与 `SPK_sig`（使用 Bob 的 `IK_sign_pub`），验签失败直接中止并报警。
   - Alice 生成临时密钥 `EK_A`，计算标准 4 个（若无 OPK 则 3 个）DH 共享秘密并经 HKDF-SHA256 派生初始根密钥 `RK`（与关联数据 `AD = IK_A || IK_B`），同时消耗服务端该 `OPK`。
   - 首条加密消息携带 `PreKeySignalHeader`（包含 Alice 的 `IK_dh_pub`, `EK_A_pub`, 使用的 `SPK_id`, `OPK_id`）。
   - Rust Core 在本地 OPK 库存低于阈值（如 `< 20`）时自动生成补充并上传服务端，定期（如每 7 天）轮换 `SPK`。
2. **Double Ratchet（双棘轮）持续通信**：
   - 严格实现 Signal Double Ratchet 规范：对称密钥棘轮（KDF Chain with HMAC-SHA256）+ DH 棘轮（每次回复轮换新的 X25519 Ephemeral Keypair）。
   - 消息加密采用 `ChaCha20-Poly1305`（Key 32B，Nonce 12B，AAD 绑定发送方 ID、接收方 ID、消息序列号、DH 公钥及协议版本）。
   - **乱序与丢包处理**：在 SQLCipher 数据库中持久化 `SkippedMessageKeys` 映射 `(dh_pub, msg_index) -> msg_key`，单个会话最多保留 `MAX_SKIP = 2000` 个跳过密钥与 7 天过期清理，防止恶意包消耗内存。

### 4.3 群聊 E2EE：Sender Keys + 签名群状态防注入
1. **群组拓扑与管理员防篡改机制（Anti-Equivocation）**：
   - 群组拥有唯一 `group_id`（UUIDv4）与单调递增 `epoch`（初始为 1）。
   - 群状态快照 `GroupState`（包含 `group_id`, `epoch`, `member_list` 及其 `IK_sign_pub`, `admin_list`, `prev_state_hash`）**必须由群主或群管理员使用其 `IK_sign_priv` 进行 Ed25519 签名**。
   - 客户端每次收到群状态变更或群消息时，校验新 `GroupState` 的 `epoch` 递增、`prev_state_hash` 链式衔接以及操作者在上一 `epoch` 拥有管理员权限；**彻底阻止恶意服务端在未经管理员同意的情况下向群内静默注入窃听者**。
2. **Sender Keys 发送与分发**：
   - 每个成员 $u$ 在当前 `epoch` 为该群生成独立的 `SenderKeyState`：`chain_id` (u32), `iteration` (u32), `chain_key` (32B), `signing_key` (Ed25519 密钥对)。
   - $u$ 在首次发送群消息前（或成员变动轮换后），构造 `SenderKeyDistributionMessage`（包含 `group_id`, `epoch`, `chain_id`, `iteration`, `chain_key`, `signing_pub`），**通过与每位在线/离线群成员之间已建立的 1对1 Double Ratchet 通道逐一加密发送**。
   - 发送群聊消息时，$u$ 推进一次 `chain_key` 得到 `message_key`，用 `ChaCha20-Poly1305` 加密消息明文并附带 `epoch` / `chain_id` / `iteration` AAD，再用 `signing_key` 对整包密文签名（防群内其他成员伪造发送者身份）。
   - 盲中继收到群消息密文信封后，按服务器缓存的群路由成员表扇出投递给其余群成员。
3. **成员变动时的密钥轮换（前向与后向保密）**：
   - **移除成员 / 成员主动退群**：管理员发布新 `epoch` 的签名 `GroupState`；所有剩余成员收到新 `epoch` 后，**立即作废旧 Sender Key 并生成全新 Sender Key**，仅向新成员列表通过 1对1 双棘轮重新分发，保证被移出者绝对无法解密此后任何群消息。
   - **邀请新成员入群**：管理员发布新 `epoch` 的签名 `GroupState`；现有成员向新成员补发（或轮换后分发）当前 Sender Key（新成员无法解密入群前的历史消息）。

### 4.4 图片与大文件流式分块 E2EE 规范
**严禁将图片或文件字节直接放入 Double Ratchet / Sender Key 报文**，必须采用“内容密钥分离 + 分块流式加密”：
1. 发送方本地为该文件生成随机 32 字节 `FileKey` 及 12 字节 `BaseNonce`（或 HKDF 按分块索引派生独立 `ChunkKey`/`ChunkNonce`）。
2. 将文件按固定大小分片（如 `CHUNK_SIZE = 1 MiB`）：
   - 第 $i$ 个分片使用 `ChaCha20-Poly1305` 加密，Nonce 确定性派生自 `(BaseNonce, chunk_index)`，AAD 绑定 `(file_uuid, chunk_index, total_chunks, is_last_chunk)`，从而严格防止分片调包、重排、截断攻击。
   - 若为图片，先在本地缩放生成 WebP/JPEG 缩略图（长边 ≤ 360px），使用独立派生密钥加密后上传（或极小缩略图 `< 16KB` 内联密文）。
3. 密文分片通过 HTTPS/TLS 流式上传到服务端盲存 Blob 区域，支持基于 `(file_uuid, uploaded_chunk_bitmap)` 的**断点续传**；上传完成后服务端返回 `blob_id`。
4. 发送方构造包含 `AttachmentDescriptor` 的消息体（含 `blob_id`, `file_name`, `file_size`, `mime_type`, `plaintext_sha256`, `ciphertext_merkle_root_or_hash`, `file_key`, `base_nonce`, `chunk_size`, `thumbnail_descriptor`），**通过 Double Ratchet / Sender Key 端到端加密后发送给对方/群组**。
5. 接收方解密聊天消息获得 `AttachmentDescriptor` 后，后台下载密文分片到本地临时目录，逐片验证 Poly1305 Tag 解密写入临时文件，最后校验完整明文 `plaintext_sha256` 一致后才原子重命名为最终文件并通知 UI。

### 4.5 安全码与本地数据库安全
- **安全码（Safety Number）**：对双方 `(user_id, IK_sign_pub, IK_dh_pub)` 按字典序拼接后执行多轮 SHA-512 迭代生成 60 位数字安全码（12 组 × 5 位数字）及对应 QR 码数据；支持对比标记 `verified = true`。
- **本地加密数据库（SQLCipher）**：
  - 所有本地聊天记录、联系人备注、草稿、Double Ratchet 链密钥、Sender Keys 均存储于 `SQLCipher`（AES-256 + PBKDF2/Argon2 KDF）加密的 `.db` 文件中。
  - 数据库解锁密钥由“用户可选本地锁屏密码 + 系统安全凭据库（Windows DPAPI / Linux Secret Service `libsecret`，无 keyring 环境则提示用户输入本地启动口令）”保护，绝对不允许在磁盘明文保存数据库密码。

---

## 5. 网络传输与本地 IPC 协议规范

### 5.1 Client <-> Blind Relay Server 协议
1. **传输安全**：
   - 使用 TLS 1.3 (`rustls`)。首次连接局域网自签名服务端时，展示服务端公钥 SHA-256 指纹（及可选管理员颁发的局域网 Root CA 证书导入），用户确认后写入客户端 Trust Store（TOFU Pinning），后续连接严格校验指纹防中间人劫持。
2. **实时信令通道 (`WSS /ws/v1`)**：
   - 帧格式：Binary WebSocket Frame，载荷为 Protobuf `ServerEnvelope`。
   - 核心消息类型：
     - `AuthChallenge` / `AuthResponse`（登录握手与心跳 Ping/Pong）
     - `PreKeyUpload` / `PreKeyFetchReq` / `PreKeyFetchResp`
     - `SendCipherMessage`（含 `msg_uuid`, `target_type` [Direct/Group], `target_id`, `epoch`, `ciphertext_payload`, `sender_timestamp`）
     - `DeliverCipherMessage`（服务端推送实时或离线积压密文）
     - `DeliveryAck`（客户端持久化到 SQLCipher 后回复 ACK，服务端才删除离线暂存）
     - `RevokeSignal`（携带撤回目标 `msg_uuid` 与发送方身份签名验证）
     - `GroupStateSync`（提交/拉取带管理员签名的群组 Epoch 状态链）
     - `OnlinePresenceNotice`（可选轻量在线状态通知）
3. **密文 Blob 文件通道 (`HTTPS /api/v1/blobs/...`)**：
   - `POST /api/v1/blobs/init`：初始化上传任务，协商分片大小与 TTL，返回 `upload_id` 与已完成分片位图（支持秒传/续传，注意秒传仅对比**密文 Hash** 或严格禁用跨用户明文哈希去重，避免泄露是否拥有同一文件的隐私侧信道！**规定：禁止跨会话明文 Hash 秒传，仅支持同一 `upload_id` 断点续传**）。
   - `PUT /api/v1/blobs/{upload_id}/chunks/{index}`：流式上传单个加密分片（带 `Content-Range` 或分片校验）。
   - `POST /api/v1/blobs/{upload_id}/complete`：合并/标记可下载，返回 `blob_id`。
   - `GET /api/v1/blobs/{blob_id}`：支持 HTTP `Range` 请求头实现下载断点续传。
   - **Blob 生命周期清理**：所有已投递成员 ACK 完毕且超过保留窗口（或超过服务端配置最大 TTL 如 7 天）自动清理服务端密文 Blob。
4. **mDNS 局域网发现与服务端运维配置**：
   - 服务端广播 `_lanwechat._tcp.local.`，TXT 记录附带 `ver=1`, `fp=<cert_sha256_prefix>`, `name=<server_display_name>`。
   - `wechat-server` 需提供完整的 TOML 配置文件与 CLI 参数支持（如 `--config`, `--bind`, `--data-dir`, `--init-self-signed-cert`, `--print-fingerprint`, `--directory-mode [strict|lan_visible]`, `--max-blob-size`, `--blob-ttl-hours`），方便局域网管理员一键部署并导出证书指纹供客户端校验。

### 5.2 Qt UI <-> Rust Core 本地 IPC 协议
1. **传输通道**：
   - 使用 Qt 原生 `QLocalSocket` + Rust `interprocess` / `tokio` UDS (Linux `/tmp` 或 `$XDG_RUNTIME_DIR/lanwechat-<uid>-<pid>.sock` 权限 `0600`) / Windows Named Pipe (`\\.\pipe\lanwechat-<pid>-<random>`)。
   - **进程拉起与越权防护**：Qt 主进程启动时生成一个 256-bit 随机 `ipc_auth_token`，通过子进程标准输入（`stdin`）或受保护参数安全传入 `wechat-core`；IPC 连接建立后首帧必须发送 `IpcAuthHandshake { token }`，校验失败立即断开。
2. **帧协议与大文件边界**：
   - 协议帧：`[4-byte Big-Endian Length] + [Protobuf IpcPacket]`（分为 `Request`, `Response`, `Event` 三类，用 `request_id` 关联异步调用）。
   - **零大内存拷贝原则**：图片缩略图、原图解密、文件传输过程中，**IPC 协议只传递本地受控缓存目录的绝对文件路径与进度百分比**（例如 `local_thumb_path`, `local_file_path`, `bytes_transferred`, `total_bytes`），Qt 直接从本地磁盘流式读取图片渲染，严禁将几 MB 甚至数 GB 文件序列化进 IPC！

---

## 6. 数据库设计指引

### 6.1 服务端盲存储表 (`relay-server`)
- `users`: `user_id` PK, `ik_sign_pub`, `ik_dh_pub`, `identity_binding_sig`, `signed_prekey_blob`, `created_at`, `last_seen_at`
- `one_time_prekeys`: `user_id`, `opk_id`, `opk_pub`, `consumed` (PK: `user_id, opk_id`)
- `groups`: `group_id` PK, `current_epoch`, `latest_signed_state_blob`, `updated_at`
- `group_routing_members`: `group_id`, `user_id`, `role`（仅用于扇出投递，由已验签的 `GroupState` 派生）
- `offline_envelopes`: `id` PK, `recipient_id`, `sender_id`, `msg_uuid`, `target_type`, `target_id`, `envelope_blob`, `created_at`
- `blob_objects`: `blob_id` PK, `uploader_id`, `total_size`, `chunk_size`, `chunk_count`, `uploaded_bitmap`, `storage_path`, `status`, `expires_at`

### 6.2 客户端本地 SQLCipher 数据库 (`core-daemon`)
- `account_meta`: 本机 `user_id`, 加密身份私钥、`SPK/OPK` 状态、当前服务器配置与证书指纹、主题/快捷键本地偏好
- `contacts`: `user_id` PK, `remark_name`, `nickname`, `avatar_local_path`, `ik_sign_pub`, `ik_dh_pub`, `safety_verified`, `key_changed_unacked`, `blocked`
- `groups`: `group_id` PK, `name`, `announcement`, `my_alias`, `current_epoch`, `state_hash`, `avatar_grid_cache_path`, `muted`, `pinned`
- `group_members`: `group_id`, `user_id`, `role`, `joined_epoch`
- `conversations`: `conv_id` PK (`direct:<uid>` / `group:<gid>`), `conv_type`, `peer_id`, `last_msg_id`, `unread_count`, `at_me_count`, `draft_text`, `is_pinned`, `is_muted`, `updated_at`
- `messages`: `local_id` PK, `msg_uuid` UNIQUE, `conv_id`, `sender_id`, `msg_type` (Text/Image/File/System/Revoked), `content_json` (已解密内容与引用/提及信息), `reply_to_msg_uuid`, `send_status` (Sending/Sent/Failed/Received), `created_at`, `is_revoked`
- `attachments`: `attachment_id` PK, `msg_uuid`, `blob_id`, `file_name`, `file_size`, `mime_type`, `file_key_hex`, `local_path`, `thumb_path`, `transfer_state` (Pending/Active/Paused/Completed/Failed), `transferred_bytes`, `chunk_bitmap`
- `ratchet_sessions` & `skipped_keys` & `sender_keys`: E2EE 状态持久化表，要求任何消息入库与棘轮状态更新必须在**同一 SQLite 事务**中原子提交，防止程序崩溃导致解密成功后密钥未推进或密钥推进后消息丢失！
- `messages_fts`（SQLite FTS5 全文检索索引，可选基于 `jieba-rs` 或 N-gram 分词注入辅助列以完美支持中文分词搜索！）。

---

## 7. 高保真仿微信桌面端 Qt 6 Widgets UI/UX 规范

前端所有视觉细节、尺寸与交互流必须无限贴近微信 PC 桌面端（3.9 / 4.0 质感）。

### 7.1 窗口框架与跨平台无边框适配
- **自定义无边框主窗口 (`FramelessMainWindow`)**：隐藏系统默认标题栏，自行在右侧聊天顶部栏和最左导航栏预留可拖动空白区域，右上角提供标准的最小化、最大化/还原、关闭按钮（关闭默认最小化到系统托盘，可配置）。
- **跨平台拖动与边缘缩放**：
  - Windows：通过 `WM_NCHITTEST` + DWM 原生阴影与边缘吸附缩放（保留 Windows 11 圆角与贴靠预览）。
  - Linux (X11 / Wayland)：严禁通过手算全局坐标 `move()` 模拟拖拽（Wayland 下会失效），必须统一调用 `windowHandle()->startSystemMove()` 和 `windowHandle()->startSystemResize(edges)` 实现原生窗口拖动与八方向边缘缩放，并绘制精细 1px 边框。
- **高 DPI 与字体系**：在 `QApplication` 创建前配置 `QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough)`（Qt 6 已默认强制启用 HighDPI 缩放，禁止调用已废弃的 `AA_EnableHighDpiScaling`），优先字体栈：`Microsoft YaHei UI` (Windows), `Noto Sans CJK SC` / `Source Han Sans SC` / `WenQuanYi Micro Hei` (Linux)。

### 7.2 双主题视觉 Token 规范（Light / Dark）

| 视觉元素 | 浅色模式 (WeChat Light) | 深色模式 (WeChat Dark) | 尺寸 / 样式说明 |
| :--- | :--- | :--- | :--- |
| 最左导航栏背景 | `#2E2E2E` | `#1E1E1E` | 宽 `56px`，图标默认 `#8C8C8C`，选中 `#07C160` |
| 会话列表背景 | `#F7F7F7`（默认）/ `#DEDEDE`（选中）/ `#ECECEC`（悬停）/ `#EAEAEA`（置顶底色） | `#191919`（默认）/ `#2D2D2D`（选中）/ `#242424`（悬停）/ `#202020`（置顶底色） | 宽 `250px`（允许 `210px~360px` 拖动调整），右分割线 `1px solid` |
| 主聊天区背景 | `#F5F5F5` | `#111111` | 弹性填充剩余宽度 |
| 顶部标题栏背景 | `#F5F5F5`（底线 `#E7E7E7`） | `#111111`（底线 `#262626`） | 高 `60px`，标题 `16px` SemiBold |
| 己方文本气泡 | `#95EC69`（悬停 `#89D961`），文字 `#000000` | `#2B7A3B`（悬停 `#318842`），文字 `#E5E5E5` | 圆角 `4px~6px`，内边距 `10px 12px`，带指向小三角尖角 |
| 对方文本气泡 | `#FFFFFF`（悬停 `#FAFAFA`），文字 `#191919` | `#2C2C2C`（悬停 `#333333`），文字 `#E5E5E5` | 圆角 `4px~6px`，带轻微描边或柔和边缘 |
| 微信品牌主色 / 发送按钮 | `#07C160` / 发送底 `#E9E9E9` 字 `#07C160` | `#07C160` / 发送底 `#2C2C2C` 字 `#07C160` | 未读红点 `#FA5151`，`@我` 提示文字 `#FA5151` |
| 时间与系统灰条 | `#999999` / 系统提示字 `#999999` | `#6E6E6E` / 系统提示字 `#7A7A7A` | 字号 `12px`，居中显示 |
| 自定义滚动条 | 半透明灰色极细滑块（平时隐藏，悬停渐显，无上下箭头按钮） | 同左（浅灰透明滑块） | 宽 `6px`，圆角 `3px` |

### 7.3 三栏布局与核心模块细节
1. **第一栏（导航栏，56px）**：
   - 顶部：`36x36` 圆角（`4px`）本人头像 + 在线绿色/离线灰色状态指示；点击弹出精致小卡片（显示头像、昵称、账号、`我的安全码二维码`入口）。
   - 中部功能按钮：聊天（含红底白字未读总角标）、通讯录（含新好友申请角标）、文件传输汇总（查看历史所有收发文件列表）。
   - 底部功能按钮：设置按钮（菜单弹窗：主题切换、账号与加密设置、服务器连接配置、快捷键设置、导出恢复密钥、退出登录）。
2. **第二栏（会话 / 通讯录列表，可拖拽宽度）**：
   - 顶部搜索区域（高 `60px` 与右侧对齐）：圆角浅灰搜索框（放大镜图标 + 快捷键提示 `搜索`，输入时实时检索联系人、群聊及本地 FTS5 聊天记录）+ 右侧 `+` 按钮（点击发起群聊 / 添加好友）。
   - **会话项自绘 Delegate（Item 高 `64px`）**：
     - 左侧 `40x40` 圆角头像；**群聊头像使用 `GroupAvatarComposer` 将最多 9 位群成员头像按微信经典 1~9 宫格布局合成缓存为圆角方形图**。
     - 右上角未读红点角标（免打扰会话仅显示小红点而不显示数字，并在会话名右侧显示灰色静音铃铛图标）。
     - 中间上下两行：第一行会话名 + 右侧格式化时间（`HH:mm` / `昨天` / `星期X` / `yyyy/MM/dd`）；第二行摘要（带 `[草稿]`、`[有人@我]` 红字高亮前缀 + `[图片]` / `[文件] xxx` / 最新文本截断）。
     - 右键菜单：置顶/取消置顶、标为已读/未读、消息免打扰、关闭该聊天（不删记录）、删除聊天记录。
   - **通讯录视图**：搜索 + 分组折叠（“新的朋友”、“群聊”、“联系人按拼音 A-Z 排序”），点击右侧显示联系人/群详情卡片及“发消息”按钮。
3. **第三栏（主聊天工作区）**：
   - **顶部标题栏（`60px`）**：左显示会话名称 + 群人数 `（15）` + 绿色/灰色小锁图标（Hover 显示“端到端加密已开启，点击核验安全码”）；右显示 `...` 按钮（切换滑出右侧聊天详情抽屉）及窗口控制按钮。
   - **虚拟化消息流视图 (`ChatMessageListView` + `ChatMessageDelegate`)**：
     - 气泡最大宽度约束（不超过视口宽度的 `62%` 或 `520px`），带头像（`36x36` 圆角）、群聊内对方消息显示灰色昵称（支持点击头像查看名片或 `@TA`）。
     - **文本气泡**：支持文字选中复制、URL 超链接识别与可点击高亮、Emoji 图文混排（内置 Twemoji/Noto Emoji PNG 资源，确保无彩色表情字体的 ARM Linux 上依然呈现彩色精致表情）。
     - **引用回复块**：嵌套在气泡下方或气泡内侧的灰底竖条/圆角卡片（`回复 XXX: 原文摘要`），点击自动滚动定位到原消息并执行 800ms 背景脉冲高亮动画。
     - **图片气泡**：等比缩放限制在最大 `240x240`、最小 `64x64`，带 `4px` 圆角；发送/下载中叠加半透明进度圆环或百分比遮罩；失败显示红色感叹号可点击重试；双击或单击直接打开**独立图片灯箱窗口**。
     - **文件气泡（仿微信经典卡片 `240x88`）**：白底（深色模式下深灰底），左侧文件名（两行截断）+ 文件大小 + 状态文字（“已接收 / 上传中 45% / 已暂停”），右侧对应文件类型彩色矢量图标（PDF/DOC/ZIP/Code/Video/Generic），底部细长进度条；支持点击暂停/继续、双击直接打开文件、右键“在文件夹中显示”/“另存为”。
     - **撤回与重编**：己方 2 分钟内撤回显示“你撤回了一条消息  重新编辑”，点击“重新编辑”将原文本填回输入框；超过 2 分钟禁止撤回。
     - **智能滚动体验**：新消息到达时，若用户原本停留在底部附近则自动平滑滚到底部；若用户正在上翻查阅历史记录，则保持视口位置不变并在右下角弹出微信风格绿色悬浮胶囊 `↓ N 条新消息`，点击一键回到底部。顶部滚动触发分页懒加载更早历史消息（每页 30~50 条）。
   - **底部输入区（默认高 `145px`，支持顶部 `QSplitter` 拖拽上下拉伸）**：
     - 工具栏（高 `36px`）：表情按钮（弹出网格 Emoji 选择器）、发送文件按钮、发送图片按钮、截屏按钮（带下拉可选“截屏时隐藏当前窗口”）、聊天记录按钮。
     - 富文本输入框 (`ChatInputEdit` 继承 `QTextEdit`)：
       - 拦截 `Ctrl+V` 粘贴图片：弹出预览确认条或转化为内联缩略图预览待发送；粘贴文件列表直接进入待发送队列。
       - 拖拽进入 (`dragEnterEvent`/`dropEvent`)：高亮聊天区域提示“松开鼠标发送给 XXX”，弹出精美待发送确认预览框（展示文件列表/图片缩略图）。
       - `@` 触发器：群聊中输入 `@` 立即在光标上方弹出带搜索过滤的群成员列表浮层（键盘上下方向键 + Enter 选择，插入不可分割的 `@昵称 ` 原子标签并记录对应的 `user_id` 列表）。
       - 发送快捷键可配置（默认 `Enter` 发送、`Ctrl+Enter` 换行，或对调），右下角放置仿微信经典“发送(S)”按钮。
4. **独立辅助窗口与抽屉**：
   - **独立图片灯箱 (`ImageLightboxWindow`)**：深色半透明或纯黑沉浸窗口，支持滚轮缩放（`10% ~ 800%`）、鼠标拖拽平移、左右箭头切换同会话所有已解密图片、顺时针旋转 `90°`、复制原图到剪贴板、另存为、1:1 原尺寸切换。
   - **跨平台屏幕截图器 (`ScreenCaptureOverlay`)**：抓取当前桌面屏幕作为底图，覆盖半透明遮罩，支持鼠标框选区域、显示像素宽高、简单矩形/画笔/马赛克/箭头标注、双击或点勾确认复制到剪贴板并直接插入当前聊天输入框（Linux Wayland 下若原生截屏受桌面安全限制，则优雅降级调用 `xdg-desktop-portal` Screenshot 接口或系统截图工具衔接剪贴板）。
   - **右侧聊天详情抽屉 (`ChatDetailDrawer`)**：点击顶部 `...` 滑出（宽 `260px`）。
     - 单聊：对方头像与添加拉群 `+`、查找聊天记录、置顶/免打扰开关、**端到端加密安全码核验入口（展示 60 位数字对比与已验证开关）**、清空聊天记录。
     - 群聊：群成员头像网格（支持展开/搜索，管理员展示 `+` 添加与 `-` 移除按钮）、群聊名称（点击内联编辑）、群公告弹窗编辑、我在本群的昵称、查找聊天记录、置顶/免打扰、**查看群加密状态（Epoch 与成员公钥状态）**、退出/解散群聊。
   - **全局搜索浮窗/面板**：支持点击搜索结果（联系人 / 群聊 / 聊天记录片段）后直接切换会话并精确定位到对应历史消息行。

---

## 8. 多平台构建、交叉编译与打包规范

必须在 `scripts/` 与 `deploy/` 中提供可真实落地的全平台构建脚本与 CI 配置（如 GitHub Actions Workflow）：

### 8.1 构建矩阵与目标 Triples

| 组件 | Windows x86_64 | Linux x86_64 | Linux ARM64 (`aarch64`) |
| :--- | :--- | :--- | :--- |
| Rust Core & Server | `x86_64-pc-windows-msvc` | `x86_64-unknown-linux-gnu` | `aarch64-unknown-linux-gnu` |
| Qt 6 Widgets Client | MSVC 2022 + Ninja + CMake + Qt 6.5+ | GCC/Clang + Ninja + CMake + Qt 6.5+ | GCC/Clang + Ninja + CMake + Qt 6.5+ (原生/Docker QEMU/交叉编译) |

### 8.2 多平台编译关键避坑要求
1. **Rust 静态依赖消除目标机环境差异**：
   - 网络 TLS 一律使用 `rustls`，严禁依赖系统 `libssl.so`。
   - SQLCipher 编译配置：Linux x86_64 与 ARM64 优先静态链接 OpenSSL/SQLCipher（使用 `bundled-sqlcipher-vendored-openssl` 并确保无动态 `libsqlcipher.so` 依赖）；Windows MSVC 明确在构建文档/CI 中安装 Strawberry Perl + NASM（或使用 `vcpkg` 静态 triplet `x64-windows-static-md`）以一次性通过 `sqlcipher` 编译。
   - 严禁在代码中硬编码 SSE/AVX/NEON 平台指令或 Windows 盘符路径；所有运行目录遵循标准 OS 约定（Windows `%LOCALAPPDATA%\LanWeChat` / `%APPDATA%`，Linux `$XDG_DATA_HOME/lanwechat` 与 `$XDG_CONFIG_HOME/lanwechat`）。
2. **Qt 6 客户端 ARM64 与 Linux 兼容性**：
   - 在 Ubuntu 22.04 LTS 基线（或等价较低 glibc 版本环境）构建 Linux x86_64 与 ARM64 客户端，确保兼容 Ubuntu 22.04/24.04、Debian 12、树莓派 OS 64-bit、银河麒麟 V10 SP1、统信 UOS 等常见国产与通用发行版。
   - **ARM64 构建策略**：Qt 6 C++ 客户端强烈推荐采用 **ARM64 原生 Runner（如 GitHub `ubuntu-24.04-arm`）或 Docker `linux/arm64`（QEMU binfmt）容器内本地编译**，避免复杂的 Qt 交叉 sysroot 排错；若使用 `libprotobuf`，建议 Windows 通过 `vcpkg` 静态链接、Linux 打包进 AppImage 或静态编译入 `wechat-ui`。
   - 提供启动兜底探测逻辑：当检测 Linux ARM64 设备无可用 GPU/OpenGL 驱动异常时，纯 Qt Widgets 自动回退到稳定的软件光栅渲染（不崩溃、不黑屏）。
3. **产物打包要求**：
   - **Windows x86_64**：合并放入 `wechat-ui.exe` + `wechat-core.exe`（同一 `bin` 目录），执行 `windeployqt --release --no-translations`（按需保留中文/英文翻译包）生成绿色免安装压缩包 + Inno Setup (`.iss`) 安装包脚本（创建桌面与开始菜单快捷方式）。
   - **Linux x86_64 & ARM64**：客户端打包为包含 Qt 运行库、`wechat-ui` 与 `wechat-core` 的独立 **AppImage**（`linuxdeploy` + `linuxdeploy-plugin-qt`）及标准 **`.deb`** 包（附带 `.desktop` 文件与托盘图标）；服务端 `wechat-server` 打包为单静态可执行文件及支持 `linux/amd64` + `linux/arm64` 的多架构 `Dockerfile` + `systemd` 单元文件。

---

## 9. 分阶段开发实施路线（Milestone Plan）

你必须严格按以下 6 个里程碑依次实现，**每完成一个里程碑需汇报编译验证结果与测试覆盖情况，禁止跳步堆砌未验证代码**：

### Milestone 1：工程骨架、Protobuf 契约与本地 IPC 闭环
- 搭建 Cargo Workspace 与 CMake Qt 6 Widgets 工程骨架。
- 完成 `shared-proto` 定义并打通 Rust + C++ Protobuf 编译链路。
- 实现 Qt 启动拉起 `wechat-core`、Token 注入、基于 `QLocalSocket` 的双向 Request/Response/Event 通信及优雅退出机制。
- **验收标准**：点击 Qt 临时测试窗口按钮发送 Ping 到 Rust Core 并收到异步 Pong 与事件回调；Windows 与 Linux 均能成功编译运行。

### Milestone 2：盲中继服务端、身份体系与 E2EE 核心引擎
- 完成 `crates/crypto-e2ee`：Ed25519/X25519 身份绑定、X3DH、Double Ratchet、Sender Keys、Signed Group Epoch 校验、分块流式 AEAD、安全码生成。
- 完成 `crates/relay-server`：TLS 1.3 证书生成与加载、mDNS 广播、挑战-响应登录、PreKey 托管、离线信令队列与盲存 Blob 分片接口。
- 完成 `core-daemon` SQLCipher 持久化（事务级原子更新消息与棘轮状态）及 TOFU 证书指纹验证。
- **验收标准**：通过纯 Rust 端到端单元测试与双客户端无 UI 集成测试，验证服务端数据库与内存日志中完全看不到任何消息/文件明文，且能离线收发加密消息。

### Milestone 3：高保真仿微信 Qt 6 Widgets 主界面与单聊闭环
- 实现无边框窗口（Windows DWM / Linux X11&Wayland 原生拖拽缩放）、双主题 QSS 与 ThemeManager、系统托盘与通知。
- 实现三栏主界面、登录与服务端自动发现窗口、搜索框、会话列表 Delegate、基于 `QListView` + `QStyledItemDelegate` 虚拟化的聊天消息流（支持文本、Emoji 面板、引用回复、2 分钟撤回重编、右键菜单、平滑滚动与未读胶囊）。
- **验收标准**：两台机器（或同机双实例）通过局域网服务端完整跑通登录、搜索加好友、单聊文字收发、离线重连拉取、引用/撤回、安全码核验；模拟注入 10,000 条消息后滚动不卡顿。

### Milestone 4：完整群组功能与 Sender Keys 密钥轮换
- 实现新建群聊弹窗（勾选联系人）、群聊九宫格合成头像生成器（1~9 宫格动态排版缓存）。
- 实现 `@成员` 键盘浮层选择、`@我` 会话列表高亮、右侧群详情抽屉（群名称/公告修改、我的本群昵称、成员 `+`/`-` 增删、退群/解散）。
- 打通 Sender Keys 分发、Signed Group Epoch 防篡改校验，以及踢人/退群后自动作废旧 Sender Key 并通过 1对1 双棘轮向剩余成员派发新密钥的完整流程。
- **验收标准**：3 个以上客户端建群互聊；踢出某成员后，抓包/注入测试证明被踢出成员使用旧密钥无法解密新群消息，且未发生状态死锁。

### Milestone 5：图片、大文件分块 E2EE 断点续传与截屏/灯箱
- 实现分块流式 AEAD 加密上传与 Range 下载调度器、本地加密缩略图生成、暂停/继续/取消状态持久化与重启续传。
- 实现 Qt 端图片气泡进度遮罩、独立图片灯箱查看器（缩放/拖拽/旋转/切图/复制/保存）、文件气泡卡片、聊天窗文件拖拽确认弹窗、粘贴板粘贴图片发图、跨平台全屏截屏工具。
- **验收标准**：成功在 100MB~1GB 级别大文件传输中途人为断网或杀死重启客户端，重连后可从断点恢复完成且 SHA-256 校验 100% 一致；图片灯箱与截屏在 Windows 与 Linux 上可用。

### Milestone 6：全局 FTS5 中文搜索、多平台构建打包与安全审计
- 完成全局搜索（联系人、群组、SQLCipher FTS5 聊天记录片段高亮跳转定位）与“历史文件汇总”面板、密钥加密备份导出/换机导入向导。
- 编写完整的 Windows x86_64、Linux x86_64、Linux ARM64 (`aarch64`) 编译脚本、AppImage/`.deb`/Inno Setup 打包配置与 `Dockerfile`。
- 进行全链路静态检查、日志脱敏审计与压测，输出完整的构建与运维部署文档（`README.md` 与 `ARCHITECTURE.md`）。
- **验收标准**：三平台构建脚本全部跑通并产出可运行安装包/可执行包；所有自动化测试 100% 通过。

---

## 10. 自动化测试与最终验收门禁

在交付前，必须编写并跑通以下测试集（严禁通过降低断言标准绕过测试）：

1. **密码学单元测试 (`crypto-e2ee`)**：
   - X3DH 有 OPK 与无 OPK 降级路径测试。
   - Double Ratchet 连续发送、乒乓交互、乱序到达（如先收第 5 条再收第 1~4 条）、重复包重放拒绝、超出 `MAX_SKIP` 保护测试。
   - Sender Keys 群内多人乱序解密、签名篡改拒绝、成员被踢出（Epoch 递增）后旧密钥彻底失效测试。
   - 分块 AEAD 加密：模拟篡改第 $k$ 个分片 1 个字节、调换分片顺序、截断末尾分片，均必须触发认证失败并拒绝落盘。
2. **协议与安全性审计测试**：
   - 验证服务端存储的 `offline_envelopes` 与 `blob_objects` 文件不含任何可辨识的明文文本或原始文件魔数（如 PNG/PDF Header）。
   - 验证未携带合法 `ipc_auth_token` 的本地第三方进程连接 `QLocalSocket` 时被立即拒绝。
   - 验证模拟恶意服务端篡改群成员列表（无合法管理员签名）时客户端拒绝接受该 `GroupState`。
3. **性能与稳定性基准**：
   - 单会话 10,000 条混合图文消息插入后，Qt 消息列表首次加载 < 150ms，快速滚动无明显掉帧。
   - 500MB 大文件加密传输峰值内存增量受控（流式分片缓冲 < 64MB）。

---

**现在，请你先输出一份简洁清晰的《项目初始化与模块接口总览》（包含确定后的 Cargo Crates 清单、CMake 依赖检查命令与核心 `.proto` 文件草案），确认环境工具链后立即开始 Milestone 1 的编码实现。**
