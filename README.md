# LAN WECHAT

> 局域网端到端加密即时通讯。Rust 负责密码学、协议与本地持久化，Qt 6 Widgets 负责界面；盲中继只转发密文，不持有任何可读消息或文件。

LAN WECHAT 面向家庭、办公室、实验室等可信局域网。它不依赖公网账号体系，账号与身份密钥只保存在本机；两台设备连接同一个中继服务器即可一对一或群组聊天、发送图片与任意文件。

## 当前状态

| 里程碑 | 内容 | 状态 |
| --- | --- | --- |
| M1 | Workspace、Protobuf 契约、本地 IPC（Named Pipe / UDS + Token 鉴权） | 已完成 |
| M2 | 盲中继、X3DH、Double Ratchet、群组 Sender Keys、无 UI 双客户端测试 | 已完成 |
| M3 | Qt 主界面、登录、单聊、引用、撤回/重编、离线重连、搜索、在线状态、安全码 | 已完成 |
| M4 | 三人群组、群状态链、群主移出成员与新 epoch 密钥隔离 | 已完成 |
| M5 | 图片/文件分块 E2EE、断点续传、灯箱、截屏标注、拖拽确认 | 已完成（Windows 实测；Linux 构建脚本已提供） |
| M6 | FTS5 中文搜索、历史文件、密钥备份、跨平台脚本、Docker/systemd、文档 | Windows 已完成；Linux/ARM64 构建与验收进行中 |

详细的逐项验证记录见 [PROGRESS.md](./PROGRESS.md)，模块与协议设计见 [ARCHITECTURE.md](./ARCHITECTURE.md)，本轮 7 项交互优化见 [OPTIMIZATION.md](./OPTIMIZATION.md)。

## 功能

- **单聊**：X3DH 首次建链，Double Ratchet 每条消息前进；离线密文补发；未读、草稿、引用、撤回与重新编辑。
- **群聊**：签名群状态链、Sender Keys 按 epoch 轮换；移出成员后新消息使用新密钥，被移出成员无法解密。
- **端到端附件**：图片与文件按 1 MiB 明文分块，每块独立 AEAD；支持暂停、继续、取消、失败重试与断点续传；下载完成校验 SHA-256。
- **图片体验**：缩略图气泡、全屏灯箱（缩放/平移/旋转/1:1/切换/另存）、粘贴图片、截图后直接发送。
- **截屏标注**：框选后可用矩形、画笔、马赛克、箭头标注，撤销后发送到当前会话。
- **搜索**：联系人、群聊、会话标题与本地 FTS5 聊天记录；中文按字符 trigram 哈希入索引。
- **安全码**：60 位数字与 QR 码，可核对对方身份密钥指纹并标记已验证。
- **本地安全**：身份私钥使用 Windows DPAPI（Linux 为文件权限 + 应用层加密）保护；数据库中的消息正文与附件密钥为应用层 AEAD 密文。
- **Apple HIG 风格界面**：浅色/深色双主题、统一圆角与间距、克制阴影、空状态与可读的层级。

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

Windows：

```powershell
cmake -S client-qt -B client-qt/build -DCMAKE_PREFIX_PATH="D:\Qt\6.8.3\msvc2022_64"
cmake --build client-qt/build --config Release --target wechat-ui
.\client-qt\build\Release\wechat-ui.exe
```

Linux（Ubuntu 22.04/24.04）：

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-base-dev-tools libgl1-mesa-dev libxkbcommon-dev
cmake -S client-qt -B client-qt/build -DCMAKE_BUILD_TYPE=Release
cmake --build client-qt/build --target wechat-ui -j"$(nproc)"
./client-qt/build/wechat-ui
```

客户端启动时会在同目录寻找 `wechat-core` / `core-daemon`；开发构建也会回退到 `target/debug`。每个实例使用独立数据目录与 IPC 端点即可同机多开：

```powershell
$env:LANWECHAT_DATA_DIR = "D:\...\tmp\bob-profile"
$env:LANWECHAT_IPC_ENDPOINT = "\\.\pipe\lanwechat-core-bob"
.\client-qt\build\Release\wechat-ui.exe
```

### 3. 账号与好友

首次启动填写中继地址（如 `192.168.1.10:8443`）并创建账号。进入「通讯录」→「添加联系人」，可直接搜索同一中继上的用户 ID/昵称，也可手动输入 ID。双方互加后即可开始加密会话。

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

脚本自动定位 Qt（`-QtDir` 或 `QTDIR`，默认 `D:\Qt\6.8.3\msvc2022_64`），并只对客户端执行 `windeployqt`。CI 配置见 `.github/workflows/build.yml`。

### Linux x86_64 / ARM64

```bash
bash scripts/build-linux.sh
```

脚本按当前架构生成：

- `dist/LanWeChat-linux-<arch>/` 可运行目录；
- `dist/LanWeChat_<version>_<amd64|arm64>.deb`（含 `.desktop` 与图标）；
- `dist/AppDir-<arch>/`，安装 `linuxdeploy` + `linuxdeploy-plugin-qt` 后同时产出 AppImage；
- `dist/wechat-server-<arch>.tar.gz`（中继二进制 + systemd 单元）。

ARM64 建议在原生 `ubuntu-24.04-arm` Runner 或 `linux/arm64` 容器内构建，避免 Qt 交叉 sysroot。

### 中继 Docker / systemd

```bash
docker build -f deploy/Dockerfile -t lanwechat-server .
docker run -d --name lanwechat -p 8443:8443 -v lanwechat-data:/data lanwechat-server
```

systemd：

```bash
sudo install -m755 dist/wechat-server-x86_64/wechat-server /usr/local/bin/wechat-server
sudo install -m644 deploy/lanwechat-server.service /etc/systemd/system/
sudo useradd --system --home /var/lib/lanwechat lanwechat
sudo systemctl enable --now lanwechat-server
```

## 测试

```bash
cargo test --workspace --offline
cargo test -p core-daemon --offline --test large_file_resume -- --ignored --nocapture
```

`large_file_resume` 会生成 128 MiB 文件，验证上传中途暂停、恢复、接收端解密后的 SHA-256，以及中继目录不含明文。常规测试覆盖：

- 注册、X3DH、在线/离线直聊、relay 明文扫描；
- 群组 epoch 踢人与被踢成员不可解密；
- 2.5 MiB 三块附件完整往返；
- 128 MiB 断点续传（显式开启）；
- IPC Token 鉴权与帧编解码。

## 安全模型与已知限制

- **信任边界**：中继只应看到 TLS 连接、用户 ID、目标 ID、密文长度和时间。它仍能看到通信元数据，无法抵御流量分析。
- **TLS**：默认自签名证书，客户端首次信任指纹；没有 CA 体系。更换证书后需要重新确认指纹。
- **本地数据库**：Windows 未启用 SQLCipher（构建环境缺少 Perl/NASM），采用 DPAPI 保护身份私钥 + 消息正文/附件密钥应用层 AEAD；能读取当前用户磁盘文件的攻击者仍可尝试离线分析。Linux 使用权限隔离与应用层加密。
- **密钥备份**：`.lanwx` 只备份账号身份密钥（口令二次加密），不包含消息、联系人和附件；换机后需重新添加联系人。
- **已移出成员**：服务端目前不会把更新后的 `GroupState` 主动推给被移出者；其本地成员列表可能仍显示旧人数，但新 epoch 消息无法解密。这是已知限制，不影响密钥隔离。
- **平台验证**：Windows 10/11 已完成真实双/三客户端验收；Linux 构建脚本与打包配置已提供，界面基于 Qt 跨平台实现，尚未在本仓库的 CI 之外做图形环境人工验收。

## 目录

```
crates/
  shared-proto/   Protobuf 契约与长度前缀帧
  crypto-e2ee/    Ed25519/X25519、X3DH、Double Ratchet、Sender Keys、分块 AEAD
  core-daemon/    本地核心：SQLite、网络、附件、IPC、备份
  relay-server/   盲中继：rustls TLS、WebSocket、离线队列、Blob、目录
client-qt/        Qt 6 Widgets 客户端（C++20）
deploy/           Dockerfile、systemd、Inno Setup、桌面文件与图标
scripts/          Windows/Linux 构建与打包脚本
```

## 许可

MIT OR Apache-2.0。
