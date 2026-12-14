#requires -Version 5.1
<#
  启动 LAN WECHAT 中继服务器。

  默认：
    监听 0.0.0.0:8443
    服务名 LAN-TEST
    数据目录 <本脚本目录>\server-data
    启用 mDNS 局域网广播

  示例：
    .\start-server.ps1
    .\start-server.ps1 -Port 9443 -Name OFFICE-WECHAT
    .\start-server.ps1 -NoMdns
    .\start-server.ps1 -DataDir D:\LanWeChatData
#>
[CmdletBinding()]
param(
    [int]$Port = 8443,
    [string]$Name = "LAN-TEST",
    [string]$DataDir = "",
    [switch]$NoMdns,
    [string]$LogLevel = "info"
)

$ErrorActionPreference = "Stop"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Exe = Join-Path $Here "wechat-server.exe"

if (-not (Test-Path -LiteralPath $Exe)) {
    throw "找不到 wechat-server.exe：$Exe"
}

if ([string]::IsNullOrWhiteSpace($DataDir)) {
    $DataDir = Join-Path $Here "server-data"
}
if (-not (Test-Path -LiteralPath $DataDir)) {
    New-Item -ItemType Directory -Force -Path $DataDir | Out-Null
}
$DataDir = (Resolve-Path -LiteralPath $DataDir).Path

$serverArgs = @(
    "--bind", "0.0.0.0:$Port",
    "--data-dir", $DataDir,
    "--name", $Name
)
if ($NoMdns) {
    $serverArgs += "--no-mdns"
}

$env:RUST_LOG = $LogLevel

Write-Host "LAN WECHAT 中继服务器" -ForegroundColor Cyan
Write-Host "  监听端口: $Port"
Write-Host "  服务名称: $Name"
Write-Host "  数据目录: $DataDir"
Write-Host "  mDNS 广播: $(if ($NoMdns) { '关闭' } else { '开启' })"
Write-Host ""

& $Exe @serverArgs
exit $LASTEXITCODE
