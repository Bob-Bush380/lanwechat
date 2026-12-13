# LAN WECHAT 交互优化说明（2026-12-10）

本文记录本轮 7 项 UI/交互优化的目标、实现位置与验收结果。所有改动均在现有 Rust + Qt 局域网端到端加密 IM 上完成，不改变消息加密协议。

## 1. 全软件圆角，取消直角

- 全局 QSS 统一使用 8–16 px 圆角：主窗口、登录卡片、输入面板、会话选中态、菜单、按钮、文件对话框。
- 去掉 `SessionPanel` 右边线、`ChatTitleBar` 底边线、`InputPanel` 顶边线，避免“卡片套直角”的割裂感。
- `TitleButton` 由 `border-radius: 0` 改为 8 px。
- Windows 11 下通过 `DwmSetWindowAttribute(DWMWA_WINDOW_CORNER_PREFERENCE, DWMWCP_ROUND)` 请求系统圆角；Qt 侧在 `MainWindow::resizeEvent` 对非最大化窗口设置 14 px 圆角遮罩，确保无边框窗口四角不露直角。
- 登录页本身为透明窗口 + 圆角卡片，保持既有设计。

涉及：`client-qt/src/ui/ui_common.cpp`、`main_window.cpp`、`client-qt/CMakeLists.txt`（链接 `dwmapi`）。

## 2. 聊天内容与输入框无缝衔接

- 移除 `InputPanel` 顶部 1 px 分割线，聊天区与输入区使用同一背景 `#F2F2F7`，视觉上连成一体。
- 输入框改为独立圆角卡片（`QTextEdit#ChatInput`，12 px 圆角、浅灰底、无边框），不再使用透明贴边输入区。
- 输入框固定高度 72 px，删除按文本行数动态增高的逻辑；拖拽窗口只改变消息区，不改变输入区高度。
- 消息点击行为：
  - 删除 `QListView::clicked` 整行打开附件的连接；
  - 在 `MessageItemDelegate::editorEvent` 内按图片/文件卡片矩形做命中测试，只有点中附件卡片才打开或重试；
  - 双击气泡空白区域才进入“回复”，双击附件卡片不会误触回复；
  - 失败附件仅在重试图标/卡片区域触发重试。

涉及：`client-qt/src/ui/chat_widgets.cpp`、`models.cpp`、`ui_common.cpp`。

## 3. 通讯录自定义分组并同步

- 协议：
  - `ipc.proto` 新增 `ContactGroup`/`ContactGroupList`，请求 `ListContactGroups=36`、`SaveContactGroups=37`，响应字段 25，事件 `ContactGroupsChangedEvent=14`；
  - `relay.proto` 新增 `ContactGroupSnapshot`，`ServerEnvelope.contact_groups=19`。
- 服务端：
  - relay SQLite 新增 `contact_group_state(id=1, snapshot BLOB, updated_by, updated_at)`；
  - 客户端认证成功后下发当前快照；
  - 收到合法的分组快照后持久化，并广播给所有在线用户；
  - 限制：最多 100 组、组名 ≤ 40 字符、每组 ≤ 500 人。
- 客户端：
  - 通讯录按“分组 + 未分组”展示，支持新建分组、重命名、删除、把联系人移动到分组；
  - 分组是局域网共享快照：任一用户保存后，其他在线用户即时刷新；
  - 分组信息写入核心设置 `contact_groups_hex`，离线重启后保留。
- 设计边界：当前为“一个中继一份共享分组”，最后保存者生效；没有做多用户冲突合并。

涉及：`crates/shared-proto/proto/ipc.proto`、`relay.proto`、`relay-server/src/db.rs`、`ws.rs`、`core-daemon/src/app_core.rs`、`ipc_server.rs`、`net_client.rs`、`client-qt/src/ipc/pb_wire.hpp`、`client-qt/src/ui/main_window.cpp`。

## 4. 登录只输账号密码，自动发现服务器

- 登录页删除服务器地址、端口、证书指纹输入控件；只保留账号、密码（注册时多一个确认密码）。
- 登录页显示后自动调用 `DiscoverServers`，通过 mDNS 搜索局域网内可用中继；发现后显示“已发现服务器：名称 · 地址”，登录时自动 `SetServer`。
- 发现顺序优先真实局域网 IPv4：`192.168.x.x` → `10.x.x.x` → `172.16–31.x.x` → 其他 IPv4 → IPv6，避免误选 Hyper-V/WSL 的虚拟网卡地址。
- 找不到服务器时弹出搜索对话框，提供“重新搜索 / 手动输入地址 / 取消”；手动地址也只需地址，不需要用户填写指纹。
- 若本地已有保存的服务器而 mDNS 暂时搜不到，继续使用已保存地址，不强制弹窗。
- 登录口令为本机口令：首次登录设置，使用随机 salt + 80,000 轮 SHA-256 保存；它不参与 relay 认证，也不是端到端密钥，私钥仍只保存在本机。
- 旧账号首次登录若无口令，会在首次输入 ≥ 6 位密码时设置。

涉及：`client-qt/src/ui/login_window.*`、`main_window.cpp`、`core-daemon/src/app_core.rs`、`ipc_server.rs`、`net_client.rs`、`relay-server/src/lib.rs`。

## 5. 微信同款大 Emoji

- Emoji 面板从 8 列 × 40×38、20 px 字体，调整为 8 列 × 8 行、每格 44×42、字体 28 px。
- 面板尺寸 398×382，圆角 12 px，鼠标悬停/按下有浅绿反馈。
- 表情集合收敛为 64 个微信常用黄脸表情，去掉不常用符号，保证一屏可见、不滚动。
- 面板根据屏幕可用区域做左右/顶部夹取，避免贴边被截断。

涉及：`client-qt/src/ui/chat_widgets.cpp` 的 `EmojiPanel`。

## 6. 图片、文件与粘贴暂存

- 工具栏“图片”按钮只允许图片：
  - 剪贴板有图像时直接发送；
  - 否则打开仅含 `png/jpg/jpeg/gif/webp/bmp` 过滤器的图片选择框；
  - 不再回退到“任意文件”选择框。
- 工具栏“文件”按钮保持任意文件选择。
- 粘贴文件：
  - `ChatInputEdit::insertFromMimeData` 检测 `text/uri-list`，改为发出 `filesPasted`，不再直接发送；
  - 输入框上方出现“待发送 N 个文件 · 总大小”暂存区，支持多批粘贴、单个移除、清空；
  - 暂存区最多 20 个文件，自动去重；
  - 点击“发送”时文本和全部暂存文件一次性发出；
  - 粘贴截图（剪贴板只有图像、不含文件 URL）仍按图片直接发送；
  - 从资源管理器拖拽文件仍走原确认对话框，与粘贴暂存区分。

涉及：`chat_widgets.hpp/.cpp`、`main_window.hpp/.cpp`。

## 7. 群聊头像等比缩放

- `renderGroupAvatar` 原先把成员头像画进非正方形矩形，导致 2 人/3 人布局拉伸。
- 改为 `KeepAspectRatioByExpanding` + 居中裁剪（cover）：先按短边等比放大，再裁掉多余部分填入槽位。
- 2 人、3 人、4+ 人布局全部使用同一套方形/矩形槽位裁剪逻辑，不再拉伸人脸。
- 群头像整体仍使用圆角裁剪，与单人头像风格一致。

涉及：`client-qt/src/ui/ui_common.cpp`。

## 附带修复：relay 证书切换导致客户端握手失败

- 现象：relay 日志 `TLS handshake failed ... HandshakeFailure`，客户端固定旧指纹，无法连接。
- 根因：relay 默认数据目录 `./relay-data` 跟随当前工作目录；从不同目录启动会生成新证书，指纹随之变化。
- 处理：
  - 使用固定 `--data-dir .\tmp\relay` 启动，恢复旧证书与账号库；
  - relay mDNS TXT 同时广播完整指纹 `fp` 和前缀 `fp16`；
  - 客户端 `ServerInfo` 增加 `fp_full`，旧 relay 只有前缀时用 `probe_server_fingerprint` 主动探测完整证书；
  - `SetServer` 在指纹为空时自动探测，避免 TOFU 空指纹握手失败。
- 运维约束：不要从 `target\release` 用相对路径 `.\tmp\relay` 启动；固定数据目录，且 8443 只允许一个 relay 实例。

## 验收记录

- `cargo test --workspace --offline`：通过。
- `cmake --build client-qt/build --config Debug --target wechat-ui`：通过。
- `cmake --build client-qt/build-release --config Release --target wechat-ui`：通过。
- Release 实机：自动发现 `LAN-TEST · 192.168.1.2:8443`，输入账号 `alice` + 本机口令登录成功，relay 日志出现 `WS client authenticated user_id=alice`。
- 主界面截图确认：聊天区与输入区无分割线、输入框固定高度、文件气泡仅卡片可点、会话列表与标题栏无硬边线。
- Emoji 面板截图确认：8×8 大图标、44×42 命中格、面板 398×382。
- 已知待补：分组双实例即时同步、图片按钮多选、粘贴暂存区在真实桌面上的端到端截图，需要在最终验收环境再跑一遍；协议与编译已通过。

## 回滚点

- UI 圆角/输入区：`ui_common.cpp`、`chat_widgets.cpp`、`main_window.cpp`。
- 分组同步：新增 proto 字段与 relay 表为向后兼容追加，不回滚也可与旧客户端共存（旧客户端忽略未知字段）。
- 登录口令：只影响本机登录校验，不改变 relay 账号体系；如需回滚，删除设置键 `login_password_salt`、`login_password_hash` 并恢复登录页旧控件。
