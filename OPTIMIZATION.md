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

---

# 2026-12-15 工作存档

## 1. 项目检查、Release 构建与打包

- 检查：`cargo check --workspace --all-targets --offline` 通过；`cargo test --workspace --offline` 全部通过（`two_clients` 8/8、`crypto-e2ee` 9/9、`relay-server` 6/6、`shared-proto` 1/1 等）。
- 既有待办（未擅自改动）：Blob 的 `init/chunks/complete/download` 缺少签名或登录校验；`POST /api/v1/register` 对存量账号缺少身份证明；`DoubleRatchetSession::prune_skipped_keys` 无调用点；Windows 未启用 SQLCipher；`core-daemon`/`relay-server` 存在少量编译警告和 Clippy 风格告警（含 `app_core.rs` 一处两个分支完全相同的冗余 `if/else`）。
- 构建脚本：`scripts/build-windows.ps1 -Configuration Release -Offline`。
- 产物：
  - 客户端绿色压缩包 `dist\LanWeChat-Client-0.1.0-windows-x64.zip`（`wechat-ui.exe`、`wechat-core.exe` 及 Qt 运行库）；
  - 客户端安装包 `dist\LinXi-Setup-0.1.0-x64.exe`（Inno Setup，按用户安装，无需管理员权限）；
  - 服务端压缩包 `dist\LanWeChat-Server-0.1.0-windows-x64.zip`（含 `wechat-server.exe` 与启动脚本，不打入 `server-data`）。
- 冒烟验证：打包服务端临时端口 `/api/v1/health` 正常；绿色客户端独立 profile 可启动并拉起 `wechat-core.exe`；安装包静默安装/卸载退出码 0、无残留。

## 2. 断线根因修复与界面可用性修复

- **一直显示断线**：
  - 根因：mDNS 自动发现返回多个地址，代码直接取哈希集合第一个，选中本机链路本地 IPv6 `fe80::...`；拼接端口未加方括号且缺少 scope（`%10`），数据库中存成 `fe80::...:8443`，后续连接必然失败。
  - 修复：`net_client.rs` 过滤链路本地 IPv6/不可用地址，优先局域网 IPv4（`192.168.x.x` → `10.x` → `172.16-31.x`，降低 `.1` 虚拟网卡优先级）；`format_host_port` 统一处理 IPv6 方括号；`normalize_addr` 兼容并修复旧的坏地址；登录时若地址不可用自动重走局域网发现并持久化；`set_server` 校验并拒绝链路本地 IPv6。实机保留旧值登录自动修复为 `192.168.3.15:8443` 并进入 `online`。
- **顶部断线横幅**：改为透明背景、无边框，仅保留居中一行状态文字（`updateConnectionState` / `traceBannerStyle`）。
- **设置页文字看不清**：调深浅色主题次级文字对比度（浅色 `subText #4A4A4A` / `muted #666666`，深色 `#C7C7C7` / `#9A9A9A` 语义）；新增 `controlBorder` 避免边框随文字加深；占位符、禁用态文字同步校准。
- **聊天设置复选框对勾不显示**：对勾 PNG 生成 32×32 而指示框 16×16，Qt QSS `image` 按原尺寸从左上绘制被裁剪；改为 16×16 绘制，下拉箭头由 20×20 改为 10×10，并用独立 Qt 渲染测试确认。
- 上述修复后重新测试、编译、打包并启动服务端 8443 与客户端验证通过。

## 3. 安装工作区 skill：awesome-design-md

- 上游 `https://github.com/VoltAgent/awesome-design-md.git` 实际为 134 个品牌 `DESIGN.md` 合集、无 `SKILL.md`；经确认封装为工作区级 skill。
- 位置：`.workbuddy\skills\awesome-design-md\`。
- 内容：`SKILL.md`（含 `agent_created: true`）、`references/design-md/<slug>/DESIGN.md`（134 品牌）、`references/BRANDS.md` 索引、`references/UPSTREAM-README.md`、`references/LICENSE`、`scripts/brand_ref.py`（list/search/path/copy，支持 `linear`→`linear.app` 等别名）。
- `quick_validate.py` 校验通过（`Skill is valid!`）。

## 4. 依据 Apple DESIGN.md 彻底重构 Qt UI

- 规范来源：`.workbuddy\skills\awesome-design-md\references\design-md\apple\DESIGN.md`。
- 设计 tokens：Action Blue `#0066CC` 单一强调色（focus `#0071E3`、深色链接 `#2997FF`）、Ink `#1D1D1F`、Parchment `#F5F5F7`、Canvas `#FFFFFF`、Pearl `#FAFAFC`、Hairline `#E0E0E0`、Divider `#F0F0F0`；深色表面由文档深色 tiles 推导为 `#000000 / #1D1D1F / #272729 / #2A2A2C`；移除装饰性渐变与卡片投影，仅保留细边框与表面层级。
- 字体：打包开源 Inter（Light/Regular/SemiBold/Bold，`client-qt/resources/fonts.qrc`，`CMakeLists.txt` 引入）作为 SF Pro 替代，中文回退 Microsoft YaHei UI；主标题 34px/600、侧栏标题 28px/600、聊天标题 21px/600、正文/控件 14–15px；去除规范外 500 字重。
- 结构重构：
  - 主窗口新增 44px 纯黑全局顶栏（Logo、品牌名、副标题、浅色窗口控制按钮）；左侧 76px Parchment 导航栏，选中项 Action Blue 图标 + 淡蓝圆角底。
  - 会话/通讯录侧栏统一 280px，28px 大标题 + 胶囊搜索框；选中会话淡蓝圆角高亮、蓝色未读徽标。
  - 聊天标题栏 58px/21px；气泡 18px 圆角无尾巴（己方 Action Blue 白字、对方 Parchment 细边框）；图片/文件卡片 11px 圆角；附件徽标单色化；头像统一圆形；输入区改浮动 18px 圆角卡片，工具栏/暂存区/发送按钮胶囊化。
  - 登录页移除渐变与阴影：左侧白色编辑式品牌区（Logo、44px 主标题、23px 标语、说明文字、三条特性分隔行），右侧 Parchment 表单面板（胶囊输入框、Action Blue 主按钮），支持深色主题。
  - 设置页限宽 920px 居中、18px 白卡片 + 24px 内边距、34px 页面标题；资料输入框与分组下拉 44px 胶囊；主题切换、复选框、Ghost/Danger 按钮统一重做；深色模式按钮/下拉/标题均适配。
  - 联系人详情、聊天文件、搜索浮层、菜单、Emoji 面板、Toast、图片灯箱/截屏工具栏/打印对话框同步色板与圆角；空状态与提示文字对比度校准。
  - 头像改圆形裁剪，Logo 改为 Action Blue 圆角方块 + 白色气泡，附件徽标改为单色 paper 风格。
- 顺带修复的 Qt 样式问题：QSS `border-radius` 大于控件半高会失效（改为有限值/固定高度）；容器裸 `background: transparent` 会级联覆盖子控件背景（改为 `objectName` 限定选择器）；登录标题、空状态标题等固定深色文字改为主题 token；修复 `profileGroupCombo_` 高度与 `StyledComboBox` 圆角/最小高度；修复线性图标在深色顶栏的颜色刷新。
- 验证：临时 profile 实机截图核对登录页、主界面、会话气泡、联系人、聊天文件、设置页浅色/深色以及主题切换；`scripts/build-windows.ps1 -Configuration Release -Offline` 重新打包并启动服务端与客户端。

## 5. 深色登录页缺字修复与主题切换按钮调整

- **缺字根因**：`client-qt/src/ui/login_window.cpp` 的 `BrandPanel::paintEvent` 硬编码 `#1d1d1f`（主标题/标语/特性标题）、`#7a7a7a`（辅助文字）、`#f0f0f0`（分隔线）；深色背景上深色标题不可见。全部改为主题 token：`theme.text` / `theme.muted` / `theme.border`。
- **主题切换按钮**（经确认采用圆形太阳/月亮图标方案）：
  - `ui_common.hpp/.cpp` 的 `Icon` 新增 `Sun`、`Moon` 与对应 `drawIconShape` 矢量绘制。
  - 登录页右上角主题按钮改为 36×36 圆形 `QToolButton#ThemeToggleBtn`（`cardBg` 底、`controlBorder` 细边框、hover `accent`、pressed `selectedBg`），替换原灰色眼睛图标。
  - 浅色模式显示月亮（点击切深色），深色模式显示太阳（`#2997FF`，点击切浅色），tooltip 提示目标模式；`themeChanged` 时同步刷新主题按钮与最小化/关闭图标颜色。
- 实机截图验证浅色/深色登录页均正常显示，重新打包并重启服务端与客户端。

## 6. 登录页左右面板分割线与深色配色调整

- 问题：深色模式 `BrandPanel` 与 `FormPanel` 同为 `#1D1D1F`，中间无层次、无分割线；浅色为 `#FFFFFF` 与 `#F5F5F7` 有轻微层次。
- 调整：
  - `QWidget#BrandPanel` 背景由 `{{cardBg}}` 改为 `{{windowBg}}`（浅色 `#FFFFFF`，深色 `#000000`）；
  - `QWidget#FormPanel` 保持 `{{sidebarBg}}`（浅色 `#F5F5F7`，深色 `#1D1D1F`）；
  - `BrandPanel::paintEvent` 右侧边缘绘制 1px `theme.border` 分割线（浅色 `#E0E0E0`，深色 `#333336`）。
- 实机截图确认浅/深色层次与分割线；重新打包产物并启动服务端与客户端。

## 7. 最终运行状态与产物（2026-12-15 23:46）

- 服务端：`dist\LanWeChat-Server\wechat-server.exe --bind 0.0.0.0:8443 --data-dir dist\LanWeChat-Server\server-data --name LAN-TEST`，PID `7956`，`/api/v1/health` 返回 `status: ok`。
- 客户端：`dist\LanWeChat-Client\wechat-ui.exe`，PID `22156`；`wechat-core.exe`，PID `19924`。
- 最终产物：
  - `dist\LanWeChat-Client-0.1.0-windows-x64.zip`
  - `dist\LinXi-Setup-0.1.0-x64.exe`
  - `dist\LanWeChat-Server-0.1.0-windows-x64.zip`
- 打包备注：打包时 `dist\LanWeChat-Client` 空目录曾被句柄占用导致 `Remove-Item` 失败，临时复用该目录完成打包后已恢复 `scripts/build-windows.ps1` 原样。
