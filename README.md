# LAN WECHAT（邻犀 / LinXi）

> 局域网端到端加密即时通讯，应用显示名为「邻犀」。Rust 负责密码学、协议与本地持久化，Qt 6 Quick/QML 负责界面（C++20 控制器与 IPC 桥接）；盲中继只转发密文，不持有任何可读消息或文件。

LAN WECHAT 面向家庭、办公室、实验室等可信局域网。它不依赖公网账号体系，账号与身份密钥只保存在本机；两台设备连接同一个中继服务器即可一对一或群组聊天、发送图片与任意文件。

## 当前状态

| 里程碑 | 内容 | 状态 |
| --- | --- | --- |
| M1 | Workspace、Protobuf 契约、本地 IPC（Named Pipe / UDS + Token 鉴权） | 已完成 |
| M2 | 盲中继、X3DH、Double Ratchet、群组 Sender Keys、无 UI 双客户端测试 | 已完成 |
| M3 | Qt Quick/QML 主界面（由早期 Widgets 界面重构）、登录、单聊、引用、离线重连、搜索、在线状态（撤回与安全码展示已移除） | 已完成 |
| M4 | 三人群组、群状态链、群主移出成员与新 epoch 密钥隔离 | 已完成 |
| M5 | 图片/文件分块 E2EE、断点续传、全屏图片查看器、截屏标注、拖拽暂存 | 已完成（Windows 实测；Linux 构建脚本已提供） |
| M6 | FTS5 中文搜索、历史文件、密钥备份、跨平台脚本、Docker/systemd、文档 | Windows 已完成；Linux x86_64/ARM64/LoongArch64 构建与 deb 打包脚本已提供，图形环境验收待完成 |

详细的逐项验证记录见 [PROGRESS.md](./PROGRESS.md)，模块与协议设计见 [ARCHITECTURE.md](./ARCHITECTURE.md)，交互优化记录见 [OPTIMIZATION.md](./OPTIMIZATION.md)。

## 功能

- **单聊**：X3DH 首次建链，Double Ratchet 每条消息前进；离线密文补发；未读、草稿、引用；引用预览显示在气泡下方（含发送方与缩略图/文本），已引用的消息不会重复触发引用或覆盖当前引用；不提供消息撤回功能。
- **群聊**：签名群状态链、Sender Keys 按 epoch 轮换；移出成员后新消息使用新密钥，被移出成员无法解密；支持添加成员、修改群公告、我的群昵称、退出与解散群聊，群信息展示群主/管理员/成员角色与短群 ID。群主解散群聊会清除中继群状态并通知所有成员（离线成员登录后补发）；被移出成员（含离线）会收到通知并清除本地群；离线成员重连后自动补齐落后的群状态链并继续收发新 epoch 消息。
- **端到端附件**：图片与文件按 1/2/4 MiB 自适应分块，每块独立 AEAD；支持暂停、继续、取消、失败重试与断点续传；下载完成校验 SHA-256。中继附件密文块自上传起保留 7 天后自动清理，消息记录与文本消息永久保留；过期/不存在/配额超限分别返回明确的 `FILE_EXPIRED` / `FILE_NOT_FOUND` / `FILE_QUOTA_EXCEEDED` 错误码（详见“附件 7 天保留、清理与配额”）。
- **图片与图片查看器**：图片气泡/缩略图；点击打开全屏图片查看器，支持滚轮缩放、拖动平移、双击 1:1、旋转 90°、`←/→` 切换图片、`Esc` 关闭；查看器顶部按钮与右键菜单支持复制、打印（打印界面内可切换导出为 PDF）、转发到任意会话、定位原消息、另存为、使用系统默认方式打开、在文件夹中显示、旋转与关闭；支持 `Ctrl+C` 复制、`Ctrl+S` 另存为、`Ctrl+P` 打印；聊天图片同样支持右键复制图片；支持粘贴图片与截图后暂存发送。
- **打印与 PDF 导出**：独立打印界面，支持选择打印机、份数、纸张大小（A4/A3/A5/B5/Letter）、纸张方向、自动填充、自动旋转，并可导出为 PDF 文件。
- **截屏标注**：全局快捷键 `Ctrl+Alt+A` 框选屏幕，标注工具包含矩形、画笔、马赛克（真实像素块遮罩）、箭头、撤销与重选；完成后暂存到当前会话输入区待发送。
- **搜索**：联系人、群聊、会话标题、本地文件名与本地 FTS5 聊天记录；中文按字符 trigram HMAC 哈希入索引；搜索浮层按“全部/联系人/群聊/消息/文件”分栏，可点击跳转会话并定位原消息。
- **聊天文件**：文件页与单会话文件弹窗，支持全部/文件/图片筛选、文件名搜索、打开/另存为/定位到聊天记录。
- **个人资料与好友分组**：昵称、16 款内置预设头像、上传本地图片头像、恢复默认与**自己设置的分组**；保存后经 Ed25519 签名的 `/api/v1/profile` 上报中继，并向在线用户广播 `ProfileUpdated`，离线时在重连后补推。好友看到的是对方自己设置的分组，且不能修改好友的分组。
- **局域网自动发现**：登录后自动拉取同一中继的用户目录并同步为联系人，无需手动添加；连接期间每 15 秒刷新目录与在线状态，新用户上线/修改资料/更换分组会自动更新到通讯录与会话列表。
- **状态与提醒**：他人离线时其头像在所有界面自动置灰；收到新消息且窗口未激活时任务栏图标闪烁、托盘图标红点闪烁并弹出系统通知；断线/重连提示以顶部横幅形式显示在所有页面。
- **窗口与托盘**：无边框圆角窗口，支持窗口置顶、最小化、最大化/还原与关闭；开启“关闭窗口时最小化到托盘”且托盘可用时，关闭按钮仅隐藏窗口不退出；左键/双击托盘图标恢复主窗口，右键菜单提供“显示主窗口/退出”。
- **会话与消息管理**：置顶、免打扰、查找聊天内容、删除会话/消息；消息右键支持复制、复制图片、引用、查看/打开附件、另存为、打开所在文件夹、暂停/继续/取消/重试传输、删除；群聊支持 `@昵称` / `@所有人` 提及检测。
- **本地安全**：身份私钥使用 Windows DPAPI（Linux 为文件权限 + 应用层加密）保护；数据库中的消息正文与附件密钥为应用层 AEAD 密文；按账号分目录 `<data_dir>/<uid>/{chat_data,chat_files}` 存储。
- **加密迁移备份**：保留旧版 v1 身份密钥备份（`.lanwx`，仅身份私钥）；新增 v2 完整迁移备份（输入独立于登录密码的备份密码，PBKDF2-HMAC-SHA256 210,000 次 + ChaCha20-Poly1305），包含身份私钥、SPK/OPK、本地数据库解密密钥（vault key）、Double Ratchet 会话状态、群组状态与 Sender Keys，以及加密的本地聊天资料快照。支持导出/导入离线备份文件，也支持上传到中继（仅保存密文）后在新设备下载恢复；忘记备份密码将无法恢复，服务器无法找回。
- **现代圆角风格界面（Qt Quick/QML）**：浅色/深色双主题、5 套主题色（默认微信绿，另有经典蓝、暮光紫、活力橙、玫瑰红）、统一圆角与卡片层级、无边框圆角窗口；登录页采用左侧半屏主题色品牌区 + 右侧表单布局；启动/重连 Splash；应用品牌为「邻犀」。
- 其余保留项：安全码由核心内部计算但对用户透明（不提供界面展示/导出）、密钥备份、系统托盘与桌面通知。

## 快速开始

### 1. 启动中继服务器

```powershell
cargo run -p relay-server --release -- `
  --bind 127.0.0.1:8443 `
  --data-dir .\tmp\relay `
  --name LAN-TEST `
  --no-mdns
```

首次启动会在数据目录生成自签名 TLS 证书。记下终端输出的 SHA-256 指纹，登录时可选填入；留空则采用首次信任（TOFU）。生产环境建议把中继部署在独立主机，并开放 TCP `8443`。

> 启动中继时务必显式指定固定的 `--data-dir`。默认值 `./relay-data` 跟随当前工作目录：从不同目录启动会生成新证书，已固定旧指纹的客户端会以 TLS `HandshakeFailure` 拒绝连接。

### 2. 构建并启动客户端

Windows（需要 Qt 6.12.1 `msvc2022_64`，包含 Qt Quick / Quick Controls 2，可选 Qt PrintSupport 用于打印与 PDF 导出）：

```powershell
cmake -S client-qt -B client-qt/build -DCMAKE_PREFIX_PATH="D:\Qt\6.12.1\msvc2022_64"
cmake --build client-qt/build --config Release --target wechat-ui
.\client-qt\build\Release\wechat-ui.exe
```

Linux（Ubuntu 22.04/24.04，依赖与 `scripts/build-linux.sh` 一致）：

```bash
sudo apt install build-essential cmake pkg-config libgl1-mesa-dev libxkbcommon-dev \
  qt6-base-dev qt6-base-dev-tools libqt6network6 \
  qt6-declarative-dev qt6-declarative-dev-tools \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs \
  qml6-module-qtquick-window qml6-module-qtquick-layouts qml6-module-qtqml \
  qml6-module-qtqml-models qml6-module-qtqml-workerscript
cmake -S client-qt -B client-qt/build -DCMAKE_BUILD_TYPE=Release
cmake --build client-qt/build --target wechat-ui -j"$(nproc)"
./client-qt/build/wechat-ui
```

无 GPU/DRI 的 Linux 环境会自动回退软件渲染，也可显式设置 `LANWECHAT_SOFTWARE_RENDER=1`。

客户端启动时会在同目录及 `target/release`、`target/debug` 等路径寻找 `wechat-core` / `core-daemon`，找不到时可设置 `LANWECHAT_CORE_BIN` 指定核心路径。每个实例使用独立数据目录与 IPC 端点即可同机多开：

```powershell
$env:LANWECHAT_DATA_DIR = "D:\...\tmp\bob-profile"
$env:LANWECHAT_IPC_ENDPOINT = "\\.\pipe\lanwechat-core-bob"
.\client-qt\build\Release\wechat-ui.exe
```

### 3. 账号与好友

首次启动会自动通过 mDNS 发现同一局域网内的中继服务器（也可手动输入中继地址），随后按界面提示创建账号或登录。进入「通讯录」→「添加联系人」，可直接搜索同一中继上的用户 ID/昵称，也可手动输入 ID。双方互加后即可开始加密会话。

## 打包

### Windows x86_64

```powershell
.\scripts\build-windows.ps1 -Configuration Release
```

产物已经拆成客户端和服务端两个独立目录、两个独立 zip：

- `dist\LanWeChat-Client\`：`wechat-ui.exe`、`wechat-core.exe`、Qt 运行库和客户端文档；
- `dist\LanWeChat-Server\`：`wechat-server.exe`、启动命令和 `server-data\`，不含 Qt；
- `dist\LanWeChat-Client-0.1.0-windows-x64.zip`；
- `dist\LanWeChat-Server-0.1.0-windows-x64.zip`（不包含 `server-data`）；
- 安装 Inno Setup 6 后自动生成客户端安装包 `dist\LinXi-Setup-0.1.0-x64.exe`（`PrivilegesRequired=lowest`，按用户安装，不需要管理员）。

  Inno Setup 官方安装包不自带简体中文语言文件，首次编译前需把 `ChineseSimplified.isl` 放到 `<Inno Setup 6>\Languages\`（可用 `winget install JRSoftware.InnoSetup` 安装后补文件）。

服务端目录内置启动脚本：

```text
start-server.cmd              # 默认 8443、服务名 LAN-TEST、数据目录 server-data
start-server-no-mdns.cmd      # 关闭 mDNS
start-server-debug.cmd        # debug 日志
start-server.ps1              # 可传 -Port / -Name / -DataDir / -NoMdns / -LogLevel
```

重新打包会保留 `dist\LanWeChat-Server\server-data`，但该目录不会进入 zip。迁移服务器时必须单独复制整个 `server-data`，否则会生成新证书并导致客户端连接失败。

脚本自动定位 Qt（`-QtDir` 或 `QTDIR`，默认 `D:\Qt\6.12.1\msvc2022_64`），并只对客户端执行 `windeployqt`；支持 `-SkipRust`、`-SkipUi`、`-SkipInstaller`、`-Offline` 等参数。仓库未包含 CI 配置文件，打包以脚本实际行为为准。

### Linux x86_64 / ARM64 / LoongArch64

```bash
bash scripts/build-linux.sh                # 全量：客户端 + 中继服务端
bash scripts/build-linux.sh --client-only  # 仅客户端：不编译中继、不打服务端 tar.gz
```

架构由 `ARCH`（默认 `uname -m`）决定，支持 `x86_64|amd64`、`aarch64|arm64`、`loongarch64|loong64`。脚本生成：

- `dist/LanWeChat-linux-<arch>/`：可运行目录（客户端 `wechat-ui`/`wechat-core` 与运行库；非 `--client-only` 时同时包含 `wechat-server` 与文档）；
- `dist/LanWeChat-linux-<arch>/LanWeChat_<version>_<amd64|arm64|loong64>.deb`（含 `.desktop` 与图标）；
- `dist/AppDir-<arch>/`，安装 `linuxdeploy` + `linuxdeploy-plugin-qt` 后产出 AppImage 并复制到 `dist/LanWeChat-linux-<arch>/`；
- `dist/LanWeChat-linux-<arch>/wechat-server-<arch>.tar.gz`（中继二进制 + systemd 单元；仅 `--client-only` 时跳过）。

#### 单独打客户端 deb

只打包已有客户端产物，不编译、不涉及服务端：

```bash
bash scripts/build-deb.sh --dist dist/LanWeChat-linux-x86_64 --arch amd64 --mode bundled
```

- 包名 `lanwechat`，版本取自 `client-qt/CMakeLists.txt` 的 `project(VERSION)`（可用 `--version` 覆盖）；
- `--arch` 支持 `x86_64|amd64`、`aarch64|arm64`、`loongarch64|loong64`；`--output` 默认 `<dist>/LanWeChat_<version>_<amd64|arm64|loong64>.deb`；还支持 `--maintainer`、`--stage-dir`、`--keep-stage`；
- `bundled` 模式（检测到 `dist/lib` + `dist/plugins` 时 `--mode auto` 自动启用）：`Depends: libc6`，安装到 `/opt/lanwechat/`，包含 `wechat-ui`、`wechat-core`、`lib/`、`plugins/`、`qml/`（Qt Quick/QML 模块）与 `qt.conf`；入口 `/usr/bin/lanwechat`，桌面入口 `/usr/share/applications/lanwechat.desktop`；
- `system` 模式：安装 `/usr/bin/wechat-ui`、`/usr/bin/wechat-core`，依赖系统 Qt6 包；
- 控制模板、安装/卸载脚本与启动器位于 `deploy/deb/`（`control.in`、`postinst`、`postrm`、`lanwechat.desktop`、`lanwechat-launcher.sh`）；卸载时保留 `~/.local/share/lanwechat` 用户数据；
- 运行库/QML/插件依赖由 `scripts/bundle-qt-runtime.py` 收集，支持 bundled Qt 前缀的 `lib/` 与 `lib64/` 布局，以及额外的 fcitx Qt6 输入法插件。

#### 交叉编译（x86_64 主机）

- **ARM64**：目标 Qt6 使用 conda-forge `linux-aarch64` 的 `qt6-main`，宿主使用 `linux-64` 的 Qt6 宿主工具（`moc`/`rcc`/`qmlcachegen` 等）与 `aarch64-conda-linux-gnu` 交叉工具链，经 CMake toolchain 文件 + `QT_HOST_PATH` 构建；Rust 添加 `aarch64-unknown-linux-gnu` target 并指定交叉 linker/CC/CXX；fcitx Qt6 插件用交叉 g++ 重编；最后用 `scripts/build-deb.sh --arch arm64` 打包。
- **LoongArch64**：目标 sysroot 使用 Fedora 43 loongarch64 仓库（Qt 6.10.1，含 declarative/QML/插件与开发头文件），宿主使用 clang/lld 以 `--target=loongarch64-unknown-linux-gnu --sysroot=...` 交叉编译；Rust 添加 `loongarch64-unknown-linux-gnu` target 并配置 `CC_/CXX_/CARGO_TARGET_*_LINKER` 与 `--sysroot`/`-fuse-ld=lld`；fcitx Qt6 插件同样用 clang 重编；最后用 `scripts/build-deb.sh --arch loong64` 打包。
- 交叉产物无法在当前主机直接运行，建议在对应架构真机（或同架构原生环境）上安装验证；在原生 ARM64/LoongArch64 系统上也可直接执行 `bash scripts/build-linux.sh --client-only`。
- 目标系统需为 glibc 不低于产物要求的新世界系统（当前 loong64 产物要求 `glibc >= 2.39`，适配 openKylin 3.0 等；不适用于仅提供 Qt5/glibc 2.28 的旧世界系统，如银河麒麟 V10 SP1 2503）。

#### 已产出 deb（`dist/`）

| 架构 | 路径 | 构建说明 |
| --- | --- | --- |
| amd64 | `dist/LanWeChat-linux-x86_64/LanWeChat_0.1.0_amd64.deb` | 最新源码原生构建；Qt 6.12.1 运行库/QML 内置；offscreen 冒烟启动通过 |
| arm64 | `dist/LanWeChat-linux-aarch64/LanWeChat_0.1.0_arm64.deb` | conda-forge aarch64 Qt 6.12.1 交叉构建；已做 ELF 架构与依赖闭包校验 |
| loong64 | `dist/LanWeChat-linux-loongarch64/LanWeChat_0.1.0_loong64.deb` | Fedora 43 loongarch64 Qt 6.10.1 + clang/lld 交叉构建；已做 ELF 架构与依赖闭包校验 |

### 中继 Docker / systemd

```bash
docker build -f deploy/Dockerfile -t lanwechat-server .
docker run -d --name lanwechat -p 8443:8443 -v lanwechat-data:/data lanwechat-server
```

systemd：

```bash
sudo install -m755 dist/LanWeChat-linux-x86_64/wechat-server /usr/local/bin/wechat-server
sudo install -m644 deploy/lanwechat-server.service /etc/systemd/system/
sudo useradd --system --home /var/lib/lanwechat lanwechat
sudo systemctl enable --now lanwechat-server
```

也可解压 `dist/LanWeChat-linux-<arch>/wechat-server-<arch>.tar.gz` 获取中继二进制与 `lanwechat-server.service`。

## 附件 7 天保留、清理与配额

- **消息与附件解耦**：文本消息密文与消息记录永久保存在本地消息库与离线队列中；文件/图片消息只在消息密文描述符中保存 `attachment_id`、`blob_id`、`upload_id` 与加密的 `file_key` 引用等元数据，不内嵌文件二进制。附件密文块单独保存在中继 `<data_dir>/blobs/<upload_id>/`，`blob_objects` 仅记录 `created_at`、`expires_at`、密文大小、MIME 类型与上传者等非敏感元数据。删除附件密文块不会删除任何消息记录、账号或备份数据。
- **TTL 规则**：`expires_at = 服务器创建时间 + 7 天`（默认 `blob_ttl_hours = 168`），完全使用服务器时间，不信任客户端时间，也不按最后访问时间续期；同一 `upload_id` 被多个接收者引用时共享同一到期时间；已过期的上传会话续传会创建全新的 `upload_id`，不会延长旧对象寿命；文本消息不设 TTL。
- **惰性校验与错误码**：下载、分块上传、合并与删除操作均实时检查过期和删除标记。已过期返回 HTTP `410` `{"code":"FILE_EXPIRED"}`（不返回任何密文），不存在返回 `404` `FILE_NOT_FOUND`，配额超限返回 `507` `FILE_QUOTA_EXCEEDED`。即使后台清理尚未执行，过期对象也绝不会被下载。
- **客户端行为**：核心将错误码转换为 `CODE|提示` 并显示在通知与文件状态中：
  - `FILE_EXPIRED`：该文件已超过服务器 7 天保留期，无法下载，可请发送方重新发送或从本地归档恢复；
  - `FILE_NOT_FOUND`：文件不存在或已被服务器清理；
  - `FILE_QUOTA_EXCEEDED`：服务器附件存储配额已超限，请稍后重试或清理旧文件。
  过期/缺失附件的消息仍保留文本、文件名、大小与类型等元数据，但被标记为“附件不可用”且不提供重试；图片显示“已过期 · 附件不可用”遮罩。消息右键菜单提供可选的“请求对方重发”，仅预填输入框文本，不会自动发送或自动重传。
- **后台清理与竞态**：中继定时任务每 `cleanup_interval_secs`（默认 600 秒）运行：先为过期对象写入 `deleting` 标记阻止新下载/写入，再在没有任何活跃操作时删除密文目录与 `blob_objects` 行；若仍有流式下载或分块传输进行中，则保留密文并延迟到下一轮清理。清理幂等、可重试、失败仅记录 `upload_id`、大小、过期时间等非敏感信息。下载响应以流式守卫持有时长覆盖整个响应体生命周期；核心客户端先在 `.part` 中分块解密，全部完成并校验 SHA-256 后才原子重命名为成品文件，因此清理或过期不会返回半截文件。
- **存储配额**：`max_storage_bytes`（全局默认 20 GiB）与 `max_storage_per_user_bytes`（单账号默认 4 GiB）按密文占用统计（明文大小 + 每块 16 字节认证标签），新上传初始化时串行校验配额，超限直接拒绝并返回 `FILE_QUOTA_EXCEEDED`，防止 7 天内异常大量上传打爆磁盘。
- **配置项**：命令行支持 `--blob-ttl-days` / `--blob-ttl-hours`、`--cleanup-interval-secs`、`--max-storage-bytes`、`--max-storage-per-user-bytes`；TOML 配置支持 `blob_ttl_days` 或 `blob_ttl_hours`、`cleanup_interval_secs`、`max_storage_bytes`、`max_storage_per_user_bytes`。
- **与迁移备份兼容**：完整迁移备份包只包含密钥材料与加密的本地快照元数据（含附件元数据），不包含任何附件密文块，也不会绕过 TTL。换机恢复后历史文本消息可正常解密；7 天内的附件可重新下载并解密；过期附件在下载时得到明确的 `FILE_EXPIRED` 提示并按“附件不可用”展示。

## 测试

```bash
cargo test --workspace --offline
cargo test -p core-daemon --offline --test migration_backup
cargo test -p core-daemon --offline --test attachment_ttl
cargo test -p core-daemon --offline --test large_file_resume -- --ignored --nocapture
```

`large_file_resume` 会生成 128 MiB 文件，验证上传中途暂停、恢复、接收端解密后的 SHA-256，以及中继目录不含明文。常规测试覆盖：

- 注册、X3DH、在线/离线直聊、中继明文扫描；
- 群组 Sender Keys、epoch 踢人与被踢成员不可解密、离线成员补齐、解散群与离线移除通知；
- 自动发现局域网用户及仅应用对方自选分组；
- 2.5 MiB 三块附件完整往返与消息撤回禁用；
- 128 MiB 断点续传（`ignored`，需显式开启）；
- IPC Token 鉴权与帧编解码；
- 完整迁移备份：正确密码离线恢复并解密离线队列历史密文、错误密码/篡改/空备份/版本不兼容拒绝、旧版 v1 身份备份兼容、服务端重复上传幂等/覆盖版本递增/跨账号鉴权拒绝/恢复密码鉴权/中继密文无明文泄露；换机恢复后历史文本消息可读。
- 附件 TTL 与清理（`attachment_ttl`）：上传写入 7 天 `expires_at` 与 MIME 元数据、7 天内可下载解密、强制过期但未清理时惰性返回 `FILE_EXPIRED` 且不产生半截文件、清理幂等并从磁盘删除密文与元数据、清理不影响文本消息/附件消息记录/账号/备份、清理后请求返回 `FILE_NOT_FOUND`、活跃传输期间延后清理并在守卫释放后重试成功、全局与单账号配额超限返回 `FILE_QUOTA_EXCEEDED`、迁移备份仅增加附件元数据而不包含附件密文块。

## 完整迁移备份与恢复

- **备份类型区分**：旧版 v1 `.lanwx` 仍可从「设置 → 数据管理」导出/导入，仅备份身份私钥；v2 完整迁移备份使用相同扩展名但包内 `format = lanwechat-migration-backup`、`kind = full-migration`，导入时自动识别。
- **备份密码**：由用户单独设置（至少 8 位），与登录密码、本机登录口令完全分离；只保存在用户记忆中，客户端不落盘明文，服务器不可见，也不写入日志。**遗忘备份密码后无法恢复，服务器无法帮助找回。**
- **密码学参数**：备份包 JSON 信封包含 `v=2`、随机 16 字节盐、12 字节随机 nonce、KDF 参数（`PBKDF2-HMAC-SHA256`，210,000 次；当前离线依赖集不包含 Argon2id，故按需求采用 PBKDF2 回退）、`ChaCha20-Poly1305` 密文、独立 16 字节认证标签、SHA-256 完整性摘要、账号 ID/创建时间等元数据及由备份密码派生的恢复公钥。
- **备份内容**：身份密钥对、登录签名预密钥（SPK）、一次性预密钥（OPK）、本地数据库 vault key、全部 Double Ratchet 会话状态、群组签名状态、我的/对端 Sender Key 记录、群组偏好与本地聊天快照（会话、联系人、消息、附件元数据）。恢复后新设备可解密中继离线队列中的历史密文，并可直接查看迁移的本地历史消息。
- **服务端接口**（仅存客户端已加密的备份包密文，不解析、不持有备份密码或明文密钥）：
  - `PUT /api/v1/backup`：账号 Ed25519 身份签名鉴权上传；支持 `overwrite` 覆盖策略、相同内容幂等重复上传、版本号递增与保留最近 3 个版本；
  - `GET /api/v1/backup[?version=N]`：已登录设备用身份签名下载；全新设备可用由备份密码派生并在上传时登记公钥的 Ed25519 恢复密钥签名下载（`X-Backup-Auth: recovery`）；
  - `GET /api/v1/backup/meta?user_id=...`：返回账号备份是否存在、当前版本、大小、SHA-256、KDF 公共参数与恢复公钥；
  - `GET /api/v1/backup/versions`：账号身份签名鉴权列出保留版本。
  - 默认单包上限 32 MiB（可用 `--max-backup-size` 调整），空包、超限、错误签名与非本人账号访问均会被拒绝。
- **旧设备流程**：设置 → 数据管理 → 导出完整迁移备份（离线文件，主密码本地加密）或上传完整迁移备份（输入独立备份密码后仅上传密文）。
- **新设备流程**：登录页点击「从备份恢复迁移数据」，输入账号 ID 与备份密码从服务器下载，或选择本地迁移备份文件；核心验证版本、完整性摘要与 AEAD 标签，解密后在本地恢复全部密钥材料与历史数据；随后设置至少 6 位本机登录密码并登录，即可继续解密历史/离线消息。
- **冲突与回滚**：恢复时若本机已存在同一账号但身份公钥不同，会拒绝覆盖并保留现有数据；恢复前自动将目标账号原 `chat_data` 复制到 `<data_dir>/_restore_backups/<uid>-<timestamp>/`，用于异常时人工回滚。
- **安全权衡**：为恢复历史消息，完整备份会有意保留旧的 Double Ratchet/Sender Key 状态与 SPK/OPK；这会牺牲这些旧密钥的遗忘能力（前向保密权衡），但仅在用户输入备份密码后在本地内存中解密，且整包在存储/传输中保持认证加密。

## 安全模型与已知限制

- **信任边界**：中继只应看到 TLS 连接、用户 ID、目标 ID、密文长度和时间。它仍能看到通信元数据，无法抵御流量分析。
- **TLS**：默认自签名证书，客户端首次信任指纹；没有 CA 体系。更换证书后需要重新确认指纹。
- **本地数据库**：Windows 未启用 SQLCipher（构建环境缺少 Perl/NASM），采用 DPAPI 保护身份私钥 + 消息正文/附件密钥应用层 AEAD；能读取当前用户磁盘文件的攻击者仍可尝试离线分析。Linux 使用权限隔离与应用层加密。
- **密钥备份**：`.lanwx` 只备份账号身份密钥（口令二次加密），不包含消息、联系人和附件；换机后需重新添加联系人。
- **平台验证**：Windows 10/11 已完成真实双/三客户端验收；Linux 构建与打包配置已提供，并产出 x86_64/ARM64/LoongArch64 的 `.deb`（x86_64 已通过 offscreen 启动冒烟测试，其余为交叉构建与静态校验），界面基于 Qt Quick 跨平台实现，尚未在真实 Linux 图形环境完成人工验收。
- **IPC 令牌传递**：核心将随机令牌写入 `<data_dir>/ipc.token`（Linux `0600`，Windows 依赖数据目录 ACL），UI 读取后首帧握手；不是通过子进程 stdin 注入。
- **Blob HTTP 接口鉴权**：`init / chunks / complete / download` 未做签名或登录校验，仅依赖不可猜测的 `upload_id` / `blob_id`；只有 `DELETE /api/v1/blobs/{id}` 与 `/api/v1/profile` 使用 Ed25519 签名。纯内网部署下按现状保留。
- **迁移备份接口鉴权**：上传/列出/身份下载均以账号 Ed25519 身份签名鉴权；全新设备下载使用由备份密码派生的恢复密钥签名，服务器只保存恢复公钥，无法获得备份密码或解密备份包。恢复下载签名带 ±5 分钟时间窗，重放窗口内仅能重复下载同一已加密备份。
- **注册接口重放风险**：`POST /api/v1/register` 无身份证明；已存在账号可被复用公开公钥与签名重提交，从而修改显示昵称/头像或追加 OPK。纯内网环境下风险较低，是否加签待定。
- **跳过消息密钥过期**：`DoubleRatchetSession::prune_skipped_keys` 已实现但当前无调用点，跳过的消息密钥不会自动按 7 天清理。

## 目录

```
crates/
  shared-proto/   Protobuf 契约与长度前缀帧
  crypto-e2ee/    Ed25519/X25519、X3DH、Double Ratchet、Sender Keys、分块 AEAD
  core-daemon/    本地核心：SQLite、网络、附件、IPC、备份
  relay-server/   盲中继：rustls TLS、WebSocket、离线队列、Blob、目录
client-qt/
  qml/            Qt 6 Quick/QML 界面（主壳、聊天、通讯录、文件、设置、登录、截图浮层与通用组件）
  src/            C++20 控制器、模型、主题桥接、IPC 与 Protobuf wire 编解码
deploy/           Dockerfile、systemd、Inno Setup、deb 控制/安装脚本、桌面文件、图标与插件
scripts/          Windows/Linux 构建打包（含 build-deb.sh）、Qt 运行库打包与 fcitx 插件脚本
```

## 许可

MIT OR Apache-2.0。
