# 开发进度记录（Progress Log）

> 本文件按 [PROMPT.md](./PROMPT.md) 的里程碑顺序记录实现、验证与已知限制。所有结论来自本机真实构建/运行，不以「代码已写」代替「功能已验收」。

## 环境

- Windows 11 x86_64，PowerShell 7.6.4
- `rustc 1.99.1` / `cargo 1.99.1`
- CMake 4.4.4，Visual Studio 18 2026（MSVC）
- Qt 6.12.1 `msvc2022_64`（`D:\Qt\6.12.1\msvc2022_64`）
- 验证用中继：`127.0.0.1:8443`，`--no-mdns`，数据目录 `tmp\relay`
- 验证账号：`alice/Alice`、`bob/Bob`、`charlie/Charlie`、`dave/Dave`（协议版本 2）

---

## Milestone 1：工程骨架、Protobuf 契约与本地 IPC 闭环

状态：**已完成**（2026-12-09）

- Cargo Workspace：`shared-proto`、`crypto-e2ee`、`core-daemon`、`relay-server`。
- `ipc.proto` / `relay.proto` 用 `prost` + `protoc-bin-vendored` 生成；4 字节大端长度前缀帧。
- `core-daemon` IPC Server：Windows Named Pipe / Linux UDS（0600）+ 256-bit Token 鉴权，`CoreReadyEvent` / 心跳 / Ping-Pong / Shutdown。
- Qt CMake 工程与零外部依赖 C++20 Protobuf wire 编解码器；`IpcClient` 负责启动核心、注入 Token 与握手。
- 验证：IPC 帧往返、Token 拒绝与合法 Ping/Pong 单元测试通过；UI 启动核心并完成握手。

## Milestone 2：盲中继、身份体系与 E2EE 核心引擎

状态：**已完成**（2026-12-09）

- `crypto-e2ee`：Ed25519/X25519 身份绑定、X3DH、Double Ratchet、Sender Keys + 签名 GroupState 链、分块 ChaCha20-Poly1305、60 位安全码。
- `relay-server`：rustls TLS 1.3 自签名证书、挑战-响应登录、PreKey 托管、离线密文队列 + DeliveryAck、Blob 分片、目录与 Presence。
- `core-daemon`：SQLite 持久化；账号/联系人/会话/消息/附件/群状态/ratchet/sender keys/outbox；TOFU 证书指纹；离线重发。
- 附件：1 MiB 明文分块，每块 +16 字节 tag；AAD 绑定 `file_uuid + index + total_size + is_last`。
- 修复：群首条消息丢失、双端同时建链 X3DH initiator 冲突、附件 AAD/密钥不一致、两处 SQLite 自死锁、连接状态事件大小写不匹配。
- 验证：`cargo test -p core-daemon --offline`
  - lib：5/5 通过；
  - `two_clients`：3/3 通过（在线/离线直聊、群 epoch 踢人、2.5 MiB 三块附件往返）；
  - relay 数据目录明文扫描通过。

## Milestone 3：Qt 主界面与单聊闭环

状态：**已完成**（2026-12-10）

- 登录/注册/服务器发现；TOFU 证书指纹；浅色/深色 Apple HIG 主题。
- 通讯录：在线状态（relay PresenceQuery）、头像首字母、联系人详情、安全码。
- 单聊：文本、未读、时间、气泡、草稿；右键引用、撤回/重新编辑；Ctrl+F 搜索。
- 离线：relay 停止后发送进入 outbox，relay 恢复后自动重连、补发。
- 好友添加：除手动输入 ID 外，新增「搜索同一局域网用户」列表；已存在的联系人置灰标记，搜索结果可直接回填 ID/昵称。已用全新账号 `dave/Dave` 实测搜索、回填并添加成功，通讯录与会话列表均出现 Dave。
- 安全码：真实 QR（Nayuki qrcodegen）+ 对方 DH 指纹；60 位数字分组显示。
- 验证（真实双/三实例）：
  - Alice ↔ Bob 双向加密文字、气泡/时间/未读；
  - 引用条双方渲染；撤回后显示「撤回了一条消息 + 重新编辑」，对方显示「对方撤回了一条消息」；
  - relay 停止→离线发送→relay 重启→自动重连补发；
  - Ctrl+F 搜索「你好」命中聊天记录；
  - 10,000 条消息冷启动 0.76 s、打开会话约 0.5 s、工作集 123–128 MB、Responding=True，首屏 50 条、上滚再加载 50 条。
- 已知限制：快速连按 Ctrl+Home 时，分页加载可能复用旧游标，停在约 09900；逐次上滚可继续。计划在 M6 之后单独修复，不影响正常消息浏览。
- 已知限制：在线状态依赖中继 `PresenceQuery`，多实例同账号会互相顶替（测试环境接受）。

## Milestone 4：群组功能与 Sender Keys 密钥轮换

状态：**已完成**（2026-12-10）

- 三客户端建群「研发一组」（`8b5d6133-9b4a-4cc4-b228-cc110d23607e`），初始 Alice owner、Bob/Charlie member。
- 群会话自动同步；群消息 Sender Keys 加解密；系统消息居中灰条（创建群聊、成员移出）。
- 群信息：短群 ID + tooltip、角色本地化、成员列表、群主「移出成员」。
- 踢人：Alice 移出 Charlie 后 epoch 递增，Alice 发送新群密钥消息，Bob 正常解密；Charlie 不可见/不可解密。
- 修复：群首条消息、`GroupState` 链应用 `old=None` 重复分发 sender key、系统消息识别 `System`/`sender_id=="system"`。
- 已知限制：被移出成员不会收到更新后的 GroupState，其本地成员数仍显示旧值；`RevokeSignal` 广播已于 2026-12-14 补齐，见「撤回加固」小节。

## Milestone 5：图片、大文件分块 E2EE 断点续传与截屏/灯箱

状态：**已完成（Windows 实测；Linux 图形验收待补）**

### 图片与灯箱

- 剪贴板粘贴图片发送成功：Alice 气泡 240×160 圆角缩略图，会话预览 `[图片]`，Bob 收到文件。
- 缩略图兜底：接收端只有 `thumb_path` 时，点击立即打开灯箱，同时后台 `AttachmentAction resume` 拉全图；下次打开全图。
- 灯箱 `ImageViewer`：1000×720 深色无边框、顶部文件名/序号/旋转/1:1/复制/另存/关闭、底部快捷键提示、左右浮动切换。
- `ImageCanvas`：自适应 fit、10%–800% 滚轮缩放、拖动平移、90° 旋转、双击 1:1。
- 单例：连续点击关闭旧灯箱再建新实例，避免多个同尺寸窗口。
- 验证截图：`viewer-fixed.png`（正常显示）、`viewer-rotated.png`（旋转 90°）。

### 附件传输

- 气泡附件状态：Pending/Active/Paused/Cancelled/Completed/Failed；右键菜单按状态显示暂停/继续/取消/重试/打开所在文件夹。
- 修复：上传/下载 Paused、Cancelled 事件使用数据库最新 `transferred_bytes`；下载 Cancelled 不再错发 Paused；`resume_transfers` 只恢复 Pending/Active/空。
- 续传可靠性修复：客户端仅信任 relay `init` 返回的 `existing_chunks`，不再仅凭本地 chunk bitmap 跳过块；上传完成时把 `transferred_bytes` 补齐到文件大小，避免 UI 进度停在 99%。
- 128 MiB 大文件断点续传测试：
  - 上传 8 MiB 后暂停，`Paused 8388736 / 134217728`；
  - `resume` 后上传完成，Bob 下载完成；
  - 接收端文件大小与源一致，SHA-256 一致；
  - relay 数据目录扫描不到文件 canary；
  - 命令：`cargo test -p core-daemon --offline --test large_file_resume -- --ignored --nocapture`，结果 `1 passed`，113.30 s。

### 截屏与标注

- 全屏框选后进入标注模式，工具栏：矩形、画笔、马赛克、箭头、撤销、取消、完成。
- 标注在选区内裁剪渲染，支持高 DPI；完成后保存 PNG 并作为图片附件发送到当前会话。
- 验证：框选 501×301，矩形、画笔、马赛克（14 px 像素块）、箭头均可见；点击「完成」后 Alice 发出带标注截图，会话内显示缩略图。
- 拖拽文件：输入框支持 `dragEnterEvent/dropEvent`；发送前确认弹窗展示文件名、单文件大小、总大小，提供取消/发送。
- 文件按钮：修复 `ChatPanel` 对空路径误走拖拽确认、导致文件选择框永远不弹出的回归；工具栏发送文件按钮现在可正常选择并发送。
- 文件选择框：改为与应用视觉一致的非原生 Qt 对话框（浅色、圆角、品牌绿发送按钮、中文标签），避免 Windows 11 旧式原生 `#32770` 自动化不可达的问题。
- 拖拽确认：延迟 120 ms 再弹确认框，避免拖拽释放事件误触「发送」；实测将 `drag-note3.txt` 拖入输入区，确认框正确显示 `1 个文件，共 43 字节`，点击发送后 Alice 会话出现文件气泡并提示「文件传输完成」。
- 文件按钮实测：通过选择框发送 `test-2_5mb.bin`，Alice 会话生成 2.5 MB 文件气泡并完成传输。
- 验证截图：`drag-confirm-dialog.png`、`drag-sent-final.png`、`file-dialog-styled.png`、`file-sent-styled.png`。

### 已知限制

- Linux 图形环境尚未做双端截图/灯箱人工验收；Qt 代码与构建脚本跨平台。

## Milestone 6：全局 FTS5 中文搜索、构建打包与安全审计

状态：**Windows 已完成；Linux x86_64 / ARM64 构建与验收待补**

- FTS5：`messages_fts(tokens, unicode61)`，中文按字符 trigram 哈希 token；`search_message_ids` 支持片段与跳转；Ctrl+F 已实测「你好」命中。
- 历史文件：聊天页文件夹按钮跳转文件页并刷新附件列表。
- 密钥备份：设置页导出/导入 `.lanwx`，口令至少 8 位，Ed25519+X25519 身份密钥加密备份；限制为仅身份密钥，不含消息/联系人/附件（UI 文案已纠正）。
- 构建与打包：
  - `scripts/build-windows.ps1`：Release/Debug、Qt 定位、`windeployqt`、zip、可选 Inno Setup；
  - `scripts/build-linux.sh`：x86_64/aarch64、`.deb`、AppDir/linuxdeploy、server tar；
  - `deploy/Dockerfile`、`deploy/lanwechat-server.service`、`deploy/inno/lanwechat.iss`、`.github/workflows/build.yml`；
  - 应用图标 `deploy/icons/lanwechat.png/.ico`。
- 已完成的打包验证：
  - Debug 包由 `build-windows.ps1 -Configuration Debug -SkipRust` 生成，绿色目录与 zip 均成功；
  - 从 `dist\LanWeChat\wechat-ui.exe` 启动，`wechat-core.exe` 同目录拉起，独立 profile 正常进入登录页；
  - `windeployqt --debug` 复制 Qt6 Core/Gui/Widgets/Network/Svg、platforms、imageformats、styles、tls 插件成功。
- Release 打包：`build-windows.ps1 -Configuration Release -Offline` 已跑通，生成 `dist\LanWeChat` 与 `dist\LanWeChat-0.1.0-windows-x64.zip`（约 31.2 MB）；从包内 `wechat-ui.exe` 以独立 profile 启动，正常进入登录/创建账号页，核心由同目录 `wechat-core.exe` 拉起。再用 Alice 实际数据启动进入主界面，验证历史会话、附件气泡、设置页备份文案和「发送文件」非原生对话框，表现与 Debug 一致。
- Inno Setup 安装包：本机当时未安装 ISCC，脚本告警跳过；`.iss` 已提供。2026-12-14 已补齐，见「安装包生成」小节。
- 文档：`README.md`、`ARCHITECTURE.md`、本文件。

## UI/交互优化迭代（2026-12-10）

状态：**Windows 已实现并编译验收；分组双实例同步待最终回归**

本轮在 Milestone 1–6 基础上完成 7 项交互优化，详细设计见 [OPTIMIZATION.md](./OPTIMIZATION.md)。

### 1. 全软件圆角

- 全局 QSS 统一 8–16 px 圆角，移除 `SessionPanel` 右边线、`ChatTitleBar` 底边线、`InputPanel` 顶边线与 `TitleButton` 直角。
- Windows 11 通过 DWM `DWMWCP_ROUND` 请求系统圆角；Qt 额外对非最大化主窗设置 14 px 圆角遮罩。
- 文件选择框、菜单、会话选中态、输入框均改为圆角卡片。

### 2. 聊天区与输入框

- 输入区与聊天区同底色、无分割线。
- 输入框固定 72 px，删除按行数动态增高，拖拽窗口不再拉高输入框。
- 删除 `QListView::clicked` 整行打开附件；改为 delegate 卡片矩形命中测试，只有点中图片/文件卡片才打开，失败卡片点重试。
- 双击气泡空白区才回复；双击附件不会误触回复。

### 3. 通讯录分组与局域网同步

- 新增 `ContactGroup`/`ContactGroupList`、`ListContactGroups=36`、`SaveContactGroups=37`、响应 25、事件 14。
- relay 新增 `contact_group_state` 表；认证后下发快照，保存后持久化并广播所有在线用户。
- 通讯录支持新建/重命名/删除分组、联系人移动分组；分组写入核心设置 `contact_groups_hex`。
- 当前为共享快照，最后保存者生效，未做多人冲突合并。

### 4. 登录与服务器发现

- 登录页只保留账号、密码（注册多确认密码），删除服务器地址/端口/指纹控件。
- 启动自动 mDNS 搜索，优先 `192.168` → `10` → `172.16–31` → 其他 IPv4 → IPv6，避免误选 Hyper-V/WSL 虚拟网卡。
- 无服务器时弹搜索对话框；已有保存地址且 mDNS 失败时继续使用保存地址，不强制弹窗。
- 本机登录口令：salt + 80,000 轮 SHA-256；不参与 relay 认证，私钥仍只在本机。

### 5. Emoji

- 面板改为 8×8、单格 44×42、字体 28 px、整体 398×382、圆角 12 px。
- 收敛为 64 个微信常用黄脸表情，一屏 8 行，不滚动。

### 6. 图片/文件/粘贴

- 图片按钮只弹图片过滤器；剪贴板有图直接发，不再回退任意文件框。
- 文件按钮保持任意文件。
- 粘贴文件改为输入框上方暂存区：多批粘贴、去重、单个移除、清空，最多 20 个，点发送一次性发出。
- 粘贴截图仍直接发图；资源管理器拖拽仍走确认框。

### 7. 群头像

- `renderGroupAvatar` 改为 `KeepAspectRatioByExpanding` + 居中裁剪；2/3/4+ 人布局均不再拉伸。

### 附带修复：relay 证书/端口事故

- 定位 `HandshakeFailure` 为 relay 默认 `./relay-data` 跟随工作目录，换目录启动生成新证书；客户端仍固定旧指纹。
- 已用固定 `--data-dir .\tmp\relay` 恢复旧证书与账号库，停止占用 8443 的错误实例。
- relay mDNS 增加完整指纹 `fp`，客户端新增 `fp_full` 与 `probe_server_fingerprint`，`SetServer` 指纹为空时自动探测。
- 运维要求：固定数据目录启动，8443 只保留一个 relay。

### 本轮验收

- `cargo test --workspace --offline`：通过。
- Qt Debug/Release 构建：通过。
- Release 实机：自动发现 `LAN-TEST · 192.168.1.2:8443`，`alice` + 本机口令登录成功，relay 记录 `WS client authenticated user_id=alice`。
- 主界面、Emoji 面板已截图确认布局；分组同步与粘贴暂存的双实例回归列为最终验收项。

## 测试汇总（2026-12-10）


| 测试 | 结果 |
| --- | --- |
| `cargo test -p core-daemon --offline` | lib 5/5，`two_clients` 3/3，全部通过 |
| `cargo test --workspace --offline` | 通过（默认测试集，不含 `--ignored` 的 128 MiB 大文件用例） |
| 7 项 UI 优化 | 圆角/输入区/附件点击/登录发现/Emoji/暂存区/群头像已实现并编译；分组双实例同步待回归 |
| `large_file_resume`（ignored） | 1/1 通过，113.30 s，128 MiB + SHA-256 |
| Qt Debug 构建 | 通过 |
| Windows Debug 绿色包 | 通过，可启动并拉起核心 |
| Windows Release 绿色包 | 通过，31.2 MB zip，可启动并进入登录页 |
| 文件按钮发送 / 拖拽确认 | 通过，2.5 MB 文件与 43 B 文件均完成传输 |
| 搜索加好友（Dave） | 通过，搜索、回填、添加、通讯录显示 |
| 10k 消息压力 | 冷启动 0.76 s，工作集 123–128 MB，Responding=True |
| 双/三实例 UI 验收 | 单聊、群聊、引用、撤回、离线、搜索、安全码、踢人已通过 |

## 客户端/服务端分包（2026-12-13）

状态：**已完成**

- `scripts\build-windows.ps1` 改为同时产出两个独立绿色目录：
  - `dist\LanWeChat-Client`：Qt UI、本机 core、`windeployqt` 运行库和客户端文档；
  - `dist\LanWeChat-Server`：只含 `wechat-server.exe`、启动脚本和文档，不含 Qt。
- 生成两个独立压缩包：
  - `dist\LanWeChat-Client-<version>-windows-x64.zip`；
  - `dist\LanWeChat-Server-<version>-windows-x64.zip`。
- 服务端目录新增 `start-server.cmd`、`start-server.ps1`、`start-server-no-mdns.cmd`、`start-server-debug.cmd` 和 `SERVER-README.md`。
- `server-data` 在重新打包时保留，但不进入服务端 zip；避免把证书和账号库随安装包分发。
- 旧合并目录 `dist\LanWeChat` 和旧合并 zip 在打包时清理。
- Inno Setup 改为只安装客户端，默认源目录 `dist\LanWeChat-Client`。

## 撤回加固：服务端删 Blob + RevokeSignal 广播（2026-12-14）

状态：**已完成（headless 集成测试 5/5 通过）**

背景：撤回此前只改双方本地状态，密文文件仍留在 `server-data\blobs` 直到 7 天 TTL；离线用户只能靠一条加密控制消息补发。

- 新增 `DELETE /api/v1/blobs/{id}`：客户端用身份私钥签名 `lanwechat.delete-blob.v1\n{blob_id}\n{ts}`，通过 `X-User-Id` / `X-Timestamp` / `X-Signature` 提交；中继校验 ±5 分钟时间窗、Ed25519 签名与 `uploader_id` 归属，随后整目录删除并清理 `blob_objects` 记录。非上传者返回 403，未签名返回 401。
- 撤回图片/文件时，核心在本地标记撤回后异步删除主文件与缩略图两个 blob；对方已下载的本地明文不受影响。
- `RevokeSignal` 全链路打通：核心用身份私钥签名 `lanwechat.revoke.v1\n{msg_uuid}\n{target_id}\n{revoked_at_ms}` 发给中继；中继验签、校验群成员身份后按 direct/group 扇出；在线接收方即时收到，离线接收方写入新表 `revoke_queue`，重连时在离线消息之后补发并在投递成功后出队，另有 30 天 janitor 清理。
- 签名规范化字符串集中在 `shared_proto::signing`，避免客户端与服务端各写一份导致签名不一致。
- 兼容性：DB 新增 `revoke_queue` 表（`CREATE TABLE IF NOT EXISTS`），旧库直接升级；协议字段 `RevokeSignal` 早已存在，无 wire 变更。
- 新增测试 `revoke_file_purges_relay_blob_and_notifies_peer` 与 `revoke_signal_is_queued_for_offline_peer`，断言 blob 目录消失、对方看到撤回、离线队列入队与出队。
- 撤回时间窗分档（2026-12-14）：文本仍为 2 分钟；图片/文件放宽到 3 小时，避免大文件上传耗时把窗口耗光。判断集中在 `revoke_window_ms()`，Qt 端 `main_window.cpp` 同步，附 `revoke_window_tests` 单测。

## 安装包生成（2026-12-14）

状态：**已完成，安装/卸载实测通过**

- 通过 `winget install JRSoftware.InnoSetup` 安装 Inno Setup 6.7.3，实际路径 `%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe`（按用户安装）；`build-windows.ps1` 的 ISCC 探测已加入该路径。
- 官方安装包不含简体中文语言文件，已补 `Languages\ChineseSimplified.isl`；缺失时 ISCC 会报 `Couldn't open include file`。
- 产物 `dist\LinXi-Setup-0.1.0-x64.exe`（约 19.3 MB，`PrivilegesRequired=lowest`，默认装到 `%LOCALAPPDATA%\Programs\LinXi`）。
- 验证：`/VERYSILENT /DIR=<临时目录>` 安装后 `wechat-ui.exe`、`wechat-core.exe`、Qt 运行库齐全；`unins000.exe /VERYSILENT` 卸载后目录清空。
- 运行时进程检测生效：客户端或服务端在跑时打包直接中止并提示先关闭。

## 功能补录（2026-12-15，源码逐模块核对）

状态：**已在代码中确认存在**；以下条目此前未写入文档，现按实际实现位置补录。

### 品牌与启动

- 应用显示名为「邻犀」（`main.cpp` 窗口名/启动 Splash、`login_window.cpp` 品牌面板、托盘与设置页版本号均为邻犀）；安装包名 `LinXi`，备份文件默认名 `linxi-backup.lanwx`。
- 启动时显示独立 Splash，核心握手/登录完成后自动关闭。

### 图片灯箱增强（`client-qt/src/ui/overlays.cpp` `ImageCanvas` / `ImageViewer`）

- 编辑模式：画笔、矩形、箭头、马赛克、文字工具，支持撤销与颜色选择；编辑结果可保存、复制或转发。
- OCR 文字识别：
  - Windows：调用 `powershell.exe` + WinRT `Windows.Media.Ocr`，语言优先级 `zh-Hans-CN → zh-Hans → zh-CN → zh-Hant-TW`，失败回退用户配置语言/可用语言；
  - Linux：调用 `tesseract -l chi_sim+eng --psm 3 tsv`；
  - 识别前会自动缩放、暗底反色与对比度增强；识别结果可全文复制、重试，也可直接在图片上划选文字并复制（`copyOcrSelection`、`parseWinRtTokens`、`parseTesseractTsv`、`preprocessImageForOcr`）。
- 打印与导出：`PrintPreviewDialog` 支持选择打印机、份数、纸张、方向、自动填充/自动旋转，可导出为 PDF（`PrintSupport`，缺失时降级提示）。
- 转发图片：`MainWindow::forwardImageToTarget` 可选择任意联系人或群聊发送（含编辑后的图片）。
- 定位原消息：灯箱内 `onLocate` 回到原会话并定位消息；复制/另存为/用系统程序打开/右键菜单。

### 个人资料与头像（`main_window.cpp` `buildSettingsPage` / `saveProfile` / `refreshProfileCard`、`app_core.rs::update_profile`）

- 设置页「个人资料」卡片：修改昵称、选择分组（可新建分组）、16 款内置预设头像（`client-qt/resources/avatars.qrc` `avatar_01.png`…`avatar_16.png`）、上传本地图片头像、恢复默认、实时预览。
- 保存后核心先落库并写 `profile_dirty=1`，再调用中继 `POST /api/v1/profile`（Ed25519 签名 + ±5 分钟时间戳窗）；成功后中继向所有在线用户广播 `ProfileUpdated`，客户端更新联系人与会话资料；离线保存会在重连后由 `flush_profile_dirty` 补推。

### 群聊与联系人管理

- 群信息弹窗（`MainWindow::showGroupInfo`）：展示群名、人数、短群 ID（tooltip 全 ID）、群公告、成员列表（头像/角色：群主/管理员/成员）；支持添加成员、修改群公告、修改我的群昵称、移出成员（群主/管理员可见）、退出群聊、解散群聊（仅群主）。
- 联系人分组菜单（`showManageGroupsMenu` / `showContactGroupMenu`）：新建分组、重命名、删除、设置我的分组、联系人移入/移出分组；分组快照保存后经中继广播给所有在线用户，离线时写入 `contact_groups_dirty` 重连补推。
- 联系人详情页：在线/离线状态、分组显示、双击或按钮进入单聊；「我」的条目显示编辑资料入口。

### 会话、消息与搜索

- 聊天信息弹窗（`showChatInfo`）：置顶聊天、消息免打扰、查找聊天内容、聊天文件、删除会话。
- 消息右键菜单（`showMessageMenu`）：复制、回复、查看图片/打开文件、另存为、打开所在文件夹、暂停/继续/取消/重试传输、撤回、删除；撤回时间窗 UI 与核心一致（文本 2 分钟、图片/文件 3 小时，`revoke_window_ms`）。
- 全局搜索浮层（`main_window.cpp` 内 `SearchOverlay`）：240 ms 防抖，分类页签 全部/联系人/群聊/聊天记录/文件；搜索联系人、群名、FTS5 聊天记录与本地文件名；点击联系人/群/消息跳转并定位，点击文件直接打开；`Esc` 关闭、`Enter` 打开当前项。
- `@` 提及检测（`MainWindow::sendText`）：群聊发送时按成员昵称匹配 `@昵称` 填充 `mentioned_ids`，`@所有人` 置 `at_all`；核心收到后累计会话 `at_me_count`。
- 聊天文件页签：全部/文件/图片筛选、搜索文件名、刷新、打开/另存为/定位到聊天记录（`ChatFilesWidget`；单会话弹窗额外支持“当前会话/全部文件”范围切换）。

### 存储与分层细节

- 账号隔离目录：`<data_dir>/<uid>/{chat_data,chat_files}`，`active_account` 记录当前账号；`migrate_legacy_root_layout` 支持从旧根布局迁移（`app_core.rs`、`main.cpp`）。
- 本地保险库：Windows DPAPI（`vault.rs`）、Linux `0600` 随机密钥文件、可选 `LANWECHAT_VAULT_PASSPHRASE`（PBKDF2-HMAC-SHA256 200,000 轮）。
- 协议控制载荷（`core-daemon/src/wire.rs` `ContentPayload`）：除文本/引用/附件外，还承载 `sender_key`、`group_state`、`request_sender_key`、`leave_group`、`dissolve_group`、`nickname` 等控制字段；`pending_group_inbox` 暂存缺少 Sender Key 的群密文并在收到分发后重放。（`revoke` 字段仅保留反序列化兼容，当前会被忽略。）

## 界面修复、消息提醒与好友自动发现（2026-12-15 第二轮）

状态：**已实现并通过 Rust 测试与 Qt 编译**

- **设置界面修复**：应用启动/切换主题时调用 `applyAppPalette` 同步 `QPalette`，修复 Windows 深色系统调色板导致的分组下拉框黑底黑字；新增下拉箭头 PNG（主题色生成）与 `QComboBox::down-arrow`/`QComboBoxPrivateContainer` 样式，修复 Windows 不显示下拉图标；勾选框/菜单勾选临时图片路径改为 Qt 可识别的本地绝对路径；禁用态主按钮改为浅底深字并显示“保存中…”，修复“保存个人资料”白字不可见。
- **弹窗中文化**：新增 `promptText` / `promptMultiLineText` / `confirmDialog`（按钮“确定/取消”），替换新建分组、重命名、群公告、我的群昵称、备份口令、图片文字标注、退出/解散群聊等全部 QInputDialog/QMessageBox 调用。
- **来消息提醒**：非激活/最小化状态下来新消息时 Windows 使用 `FlashWindowEx(FLASHW_ALL|FLASHW_TIMERNOFG)` 闪烁任务栏图标，托盘图标在红点图标与正常图标间闪烁，并弹出系统通知气泡；窗口激活后停止闪烁，托盘图标保留红点与“N 条未读消息”提示。
- **全页面断线横幅**：在导航栏右侧内容区顶部增加 `ConnectionBanner`，连接中/断线/连接失败时在所有页面显示，恢复在线自动隐藏；聊天页标题栏的细状态标签同步保留。
- **好友自动发现与自选分组**：
  - 中继 `users` 新增 `profile_group` 列，`profile` 签名串加入 `group`，`ProfileUpdated` 广播与 `/directory` 返回 `group`。
  - 核心启动/重连与每 15 秒定时拉取目录，自动创建并同步本地联系人（无需手动添加）；同时周期性刷新在线状态，仅在状态变化时推送 `ContactChanged`。
  - 本地 `contacts` 新增 `profile_group`；`contact_groups()` 改为由各联系人自己的分组派生，`save_contact_groups` 只接受本人分组并写回自己的资料广播，忽略对好友分组的修改。
  - 界面：联系人右键不再提供修改好友分组；分组管理仅保留“新建分组 / 设置我的分组”；设置页“分组”只设置自己的分组；发送消息时自动补建 direct 会话，无需先手动添加联系人。
- **离线头像置灰**：`ui_common` 新增在线状态表，联系人加载/变更时更新；`renderAvatar` 与 `AvatarWidget` 对离线用户输出灰度头像（联系人列表、会话列表、聊天气泡、群头像成员均生效）。
- **撤回 UI 清理**：移除残留的 `setReeditText` 接口，前端已无任何“撤回/重新编辑”入口或字符串。
- **测试**：新增 `auto_discovers_lan_users_and_only_self_chosen_group_applies`（自动发现联系人、仅本人分组生效、不能修改他人分组、无手动添加可直接发消息）；`cargo test --workspace --offline` 全部通过（core lib 5、two_clients 8、crypto 9、relay 6、shared-proto 1）。Qt Release 构建通过。

## 需求调整与群聊修复（2026-12-15）

状态：**已实现并通过编译与测试**

### 1. 安全码对用户透明

- 移除 Qt `SafetyDialog`（60 位数字、QR 码、设备识别码、"标记为已验证"）实现与头文件声明，并从 `client-qt/CMakeLists.txt` 移除并删除 `third_party/qrcodegen`；主界面无任何安全码展示/导出/核验入口。
- 核心仍保留 `compute_safety_number` 与 `verified` 字段作为内部/协议兼容数据，但不向用户展示。

### 2. 删除消息撤回功能

- UI：移除消息右键菜单"撤回"、已撤回消息的"重新编辑"链接及 `MsgAction::Reedit` / 委托中的撤回与重编辑绘制/命中逻辑；`MessageUpdated` 不再改写撤回预览。
- 核心：`AppCore::revoke` 保留 IPC 入口但恒返回"消息撤回功能已移除"；直聊/群聊投递遇到 `ContentPayload.revoke` 仅保存会话状态并 ACK，不再修改任何消息；移除 `RevokeSignal` 处理、`purge_revoked_attachment`（撤回时删 relay blob）、撤回时间窗常量与单测。
- 中继：删除 `RevokeSignal` 协议字段与处理、离线 `revoke_queue` 重放/清理/表创建及相关单测；`relay.proto` 移除 `RevokeSignal`（保留字段号 12 空缺）；`shared_proto::signing::revoke_payload` 删除。
- 本地数据库保留 `is_revoked` 列与字段兼容旧库；`mark_message_revoked` 改为返回错误占位。
- 测试：删除两条撤回集成测试，新增 `message_revoke_is_disabled` 断言撤回被拒绝且双方消息保持原样。

### 3. 群聊 Bug 修复

- **解散/群主退群不再复活**：
  - 新增 `DissolveGroupReq` / `GroupDissolved`（`relay.proto`）与签名规范串 `lanwechat.dissolve-group.v1\n{group_id}\n{timestamp_ms}`；中继校验群主角色与 ±5 分钟时间窗后级联删除 `groups / group_state_history / group_routing_members / group_notice_queue`，向成员推送或离线排队 `GroupDissolved`（`group_dissolve_queue`），并响应发起者请求；客户端校验签名来自当前群主后本地删群。
  - 群主调用 `leave` 直接报错"群主不能退出群聊，请使用解散群聊"；普通成员退群写本地 tombstone `left_group:<gid>`，在 `sync_groups` / `handle_group_delivery` / `handle_group_state_push` 中跳过，防止中继状态更新前或陈旧状态导致群聊复活。
- **离线成员补齐群 epoch**：`sync_groups` 每次连接对所有群拉取状态链（跳过已退群），不再只在本地无状态时拉取；`handle_group_delivery` 在 `wire.epoch > local.epoch` 时先 `fetch_and_apply_group_chain` 再重载状态并重试，仍无法匹配才 ACK 丢弃。
- **离线/在线被移出成员通知**：中继 `GroupStateSync` 保存前后对比新旧成员，向"旧成员 ∪ 新成员"扇出；对离线且被移出成员写入 `group_notice_queue`，登录后补发并在投递成功后出队；客户端应用新状态发现自己不在成员列表时删除本地群与会话。
- **权限校验**：`group_member_op("remove")` 禁止移除群主，管理员仅能移除普通成员。
- **控制载荷防伪造**：`ContentPayload.dissolve_group` 仅当发送者是本地群状态中的群主时才生效；旧路径不再由群主主动发送直接载荷。
- **群消息加解密竞态**：`SenderKeyState` 新增 `initial_chain_key` / `initial_iteration`（serde default 兼容旧数据），收到 `request_sender_key` 时回复 epoch 初始分发而非当前推进后的链状态，使暂存消息可重放解密；`apply_control_payload` 忽略低于当前群 epoch 或低 iteration 的过期分发；群 epoch 切换只清理 `epoch < 新 epoch` 的 peer sender key，避免提前到达的新 epoch 密钥被误删；`delete_group` 同时清理 `pending_group_inbox`。
- **新增测试**（`crates/core-daemon/tests/two_clients.rs`）：
  - `offline_member_catches_up_group_epoch_and_receives_messages`：Bob 离线期间群公告更新导致 epoch 推进，重连后自动补齐并解密新 epoch 群消息。
  - `dissolved_group_is_removed_everywhere_and_stays_gone`：群主不能直接退群；解散后成员本地群被清除，双方重连后群不再复活。
  - `removed_offline_member_receives_removal_notice_on_login`：成员离线被移出，登录后收到通知并清除本地群，重连后保持消失。
  - 中继单测：`group_dissolve_clears_group_state_and_membership`、`group_notice_and_dissolve_queues_dedupe`。

### 4. 本轮验证

- `cargo test --workspace --offline`：全部通过（core lib 5、two_clients 7、crypto 9、relay 6、shared-proto 1）。
- `cmake --build client-qt/build-release --config Release --target wechat-ui`：通过。
- `large_file_resume`（ignored）未在本轮重跑。

### 5. HTTP 鉴权评估结论（暂不修改）

- 纯内网环境下，Blob `init/chunks/complete/download` 未鉴权可按现状保留：中继需开放给内网任意客户端，随机 UUID 作为能力凭据；主要剩余风险是同网段用户可刷 Blob 占满磁盘或在中途冒写已知 `upload_id` 的上传。
- `POST /api/v1/register` 对已存在账号可复用公开公钥与签名重提交，理论上可改写显示昵称/头像或追加 OPK；这是与网络位置无关的完整性缺口，若后续要提高内网账号可信度，建议优先仅给该接口补"已存在账号须身份签名"校验。

## 待办 / 风险

1. 在真实 Linux 桌面（Ubuntu 22.04/24.04）完成双端截图、灯箱与附件人工验收；CI 目前只构建 `.deb`/AppDir。
2. 修复快速 Ctrl+Home 分页并发复用旧游标。
3. Windows 未启用 SQLCipher 需在构建机安装 Strawberry Perl + NASM，随后切换 `bundled-sqlcipher-vendored-openssl`。
4. 安装包已可在本机生成（见「安装包生成」）；换机器打包仍需装 Inno Setup 6 并补 `ChineseSimplified.isl`。
5. `double_ratchet::prune_skipped_keys` 已实现但没有任何调用点，跳过的消息密钥目前不会按文档所述 7 天过期。
6. Blob HTTP 接口（`init / chunks / complete / download`）未做签名或登录校验，仅依赖不可猜测的 `upload_id` / `blob_id`；只有 `DELETE /api/v1/blobs/{id}` 与 `/api/v1/profile` 验签。纯内网场景已评估暂不修改。
7. `POST /api/v1/register` 缺少对存量账号的身份证明，存在重放修改资料/注入 OPK 的理论风险（待决定是否修补）。
8. 联系人备注/屏蔽 UI 经确认不做；群管理 UI 保持现状（仅修复核心权限与协议行为）。
