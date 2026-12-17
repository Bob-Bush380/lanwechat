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
| M6 | FTS5 中文搜索、历史文件、密钥备份、跨平台脚本、Docker/systemd、文档 | Windows 已完成；Linux/ARM64 构建脚本已提供，图形环境验收待完成 |

详细的逐项验证记录见 [PROGRESS.md](./PROGRESS.md)，模块与协议设计见 [ARCHITECTURE.md](./ARCHITECTURE.md)，交互优化记录见 [OPTIMIZATION.md](./OPTIMIZATION.md)。

## 功能

- **单聊**：X3DH 首次建链，Double Ratchet 每条消息前进；离线密文补发；未读、草稿、引用；引用预览显示在气泡下方（含发送方与缩略图/文本），已引用的消息不会重复触发引用或覆盖当前引用；不提供消息撤回功能。
- **群聊**：签名群状态链、Sender Keys 按 epoch 轮换；移出成员后新消息使用新密钥，被移出成员无法解密；支持添加成员、修改群公告、我的群昵称、退出与解散群聊，群信息展示群主/管理员/成员角色与短群 ID。群主解散群聊会清除中继群状态并通知所有成员（离线成员登录后补发）；被移出成员（含离线）会收到通知并清除本地群；离线成员重连后自动补齐落后的群状态链并继续收发新 epoch 消息。
- **端到端附件**：图片与文件按 1/2/4 MiB 自适应分块，每块独立 AEAD；支持暂停、继续、取消、失败重试与断点续传；下载完成校验 SHA-256。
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

Windows（需要 Qt 6.8.3 `msvc2022_64`，包含 Qt Quick / Quick Controls 2，可选 Qt PrintSupport 用于打印与 PDF 导出）：

```powershell
cmake -S client-qt -B client-qt/build -DCMAKE_PREFIX_PATH="D:\Qt\6.8.3\msvc2022_64"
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

脚本自动定位 Qt（`-QtDir` 或 `QTDIR`，默认 `D:\Qt\6.8.3\msvc2022_64`），并只对客户端执行 `windeployqt`；支持 `-SkipRust`、`-SkipUi`、`-SkipInstaller`、`-Offline` 等参数。仓库未包含 CI 配置文件，打包以脚本实际行为为准。

### Linux x86_64 / ARM64

```bash
bash scripts/build-linux.sh
```

脚本按当前架构生成：

- `dist/LanWeChat-linux-<arch>/`：可运行目录（含客户端、核心；非 `--client-only` 时同时包含 `wechat-server` 与文档）；
- `dist/LanWeChat-linux-<arch>/LanWeChat_<version>_<amd64|arm64>.deb`（含 `.desktop` 与图标）；
- `dist/AppDir-<arch>/`，安装 `linuxdeploy` + `linuxdeploy-plugin-qt` 后产出 AppImage 并复制到 `dist/LanWeChat-linux-<arch>/`；
- `dist/LanWeChat-linux-<arch>/wechat-server-<arch>.tar.gz`（中继二进制 + systemd 单元；仅 `--client-only` 时跳过）。

ARM64 建议在原生 `ubuntu-24.04-arm` Runner 或 `linux/arm64` 容器内构建，避免 Qt 交叉 sysroot。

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

## 测试

```bash
cargo test --workspace --offline
cargo test -p core-daemon --offline --test large_file_resume -- --ignored --nocapture
```

`large_file_resume` 会生成 128 MiB 文件，验证上传中途暂停、恢复、接收端解密后的 SHA-256，以及中继目录不含明文。常规测试覆盖：

- 注册、X3DH、在线/离线直聊、中继明文扫描；
- 群组 Sender Keys、epoch 踢人与被踢成员不可解密、离线成员补齐、解散群与离线移除通知；
- 自动发现局域网用户及仅应用对方自选分组；
- 2.5 MiB 三块附件完整往返与消息撤回禁用；
- 128 MiB 断点续传（`ignored`，需显式开启）；
- IPC Token 鉴权与帧编解码。

## 安全模型与已知限制

- **信任边界**：中继只应看到 TLS 连接、用户 ID、目标 ID、密文长度和时间。它仍能看到通信元数据，无法抵御流量分析。
- **TLS**：默认自签名证书，客户端首次信任指纹；没有 CA 体系。更换证书后需要重新确认指纹。
- **本地数据库**：Windows 未启用 SQLCipher（构建环境缺少 Perl/NASM），采用 DPAPI 保护身份私钥 + 消息正文/附件密钥应用层 AEAD；能读取当前用户磁盘文件的攻击者仍可尝试离线分析。Linux 使用权限隔离与应用层加密。
- **密钥备份**：`.lanwx` 只备份账号身份密钥（口令二次加密），不包含消息、联系人和附件；换机后需重新添加联系人。
- **平台验证**：Windows 10/11 已完成真实双/三客户端验收；Linux 构建脚本与打包配置已提供，界面基于 Qt Quick 跨平台实现，尚未在真实 Linux 图形环境完成人工验收。
- **IPC 令牌传递**：核心将随机令牌写入 `<data_dir>/ipc.token`（Linux `0600`，Windows 依赖数据目录 ACL），UI 读取后首帧握手；不是通过子进程 stdin 注入。
- **Blob HTTP 接口鉴权**：`init / chunks / complete / download` 未做签名或登录校验，仅依赖不可猜测的 `upload_id` / `blob_id`；只有 `DELETE /api/v1/blobs/{id}` 与 `/api/v1/profile` 使用 Ed25519 签名。纯内网部署下按现状保留。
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
deploy/           Dockerfile、systemd、Inno Setup、桌面文件、图标与插件
scripts/          Windows/Linux 构建打包、Qt 运行库打包与 fcitx 插件脚本
```

## 许可

MIT OR Apache-2.0。
