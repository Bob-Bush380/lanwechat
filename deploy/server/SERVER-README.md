# LAN WECHAT 服务端

这个目录只包含局域网中继服务端，不包含 Qt 客户端。

```text
LanWeChat-Server\
├─ wechat-server.exe
├─ start-server.cmd
├─ start-server.ps1
├─ start-server-no-mdns.cmd
├─ start-server-debug.cmd
├─ SERVER-README.md
├─ README.md
├─ ARCHITECTURE.md
├─ build-info.json
└─ server-data\            # 首次启动后生成
```

## 启动

最简单的方式：双击 `start-server.cmd`。

默认参数：

- 监听：`0.0.0.0:8443`
- 服务名：`LAN-TEST`
- 数据目录：本目录下的 `server-data`
- mDNS 局域网广播：开启

命令行等价写法：

```powershell
.\start-server.cmd
```

## 常用命令

```powershell
# 默认启动
.\start-server.cmd

# 修改端口
.\start-server.cmd -Port 9443

# 修改服务名
.\start-server.cmd -Name OFFICE-WECHAT

# 使用固定数据目录
.\start-server.cmd -DataDir D:\LanWeChatData

# 关闭 mDNS 自动发现（客户端需手动输入地址）
.\start-server.cmd -NoMdns

# 输出 debug 日志
.\start-server.cmd -LogLevel debug

# 直接使用 PowerShell 参数
.\start-server.ps1 -Port 9443 -Name OFFICE-WECHAT -NoMdns
```

也可以直接使用两个快捷脚本：

- `start-server-no-mdns.cmd`：关闭 mDNS。
- `start-server-debug.cmd`：开启 debug 日志。

## 数据目录

首次启动会在数据目录生成：

```text
server-data\
├─ relay.db
├─ server-cert.pem
├─ server-key.pem
└─ blobs\
```

迁移服务器时必须连整个数据目录一起复制，并先停止旧服务端。只复制 `wechat-server.exe` 会生成新证书，已固定旧指纹的客户端会连接失败。

`server-data` 不会被放进服务端 zip，也不会被重新打包删除；升级时保留它即可保留账号、证书和离线消息。

## 防火墙

需要允许局域网访问 TCP `8443`（如果改了端口，用实际端口）：

```powershell
netsh advfirewall firewall add rule name="LAN WECHAT 8443" dir=in action=allow protocol=TCP localport=8443
```

mDNS 自动发现还需要允许 UDP `5353`，并确保客户端与服务端在同一局域网。

一个端口只能运行一个中继实例。若启动时报端口占用，请先关闭旧的 `wechat-server.exe`。
