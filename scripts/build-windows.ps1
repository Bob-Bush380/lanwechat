#requires -Version 5.1
<#
.SYNOPSIS
  Build and package LAN WECHAT for Windows x86_64.
.DESCRIPTION
  Produces separate portable layouts:
    dist\LanWeChat-Client   (Qt UI + local core + Qt runtime)
    dist\LanWeChat-Server   (relay server + startup commands, no Qt)
  and matching client/server zip archives. The server's server-data
  directory is preserved across rebuilds and excluded from the zip.
#>
[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    [string]$QtDir = $env:QTDIR,
    [switch]$Offline,
    [switch]$SkipRust,
    [switch]$SkipUi,
    [switch]$SkipInstaller
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Version = (Select-String -Path (Join-Path $Root "Cargo.toml") -Pattern '^version\s*=\s*"([^"]+)"').Matches[0].Groups[1].Value
if (-not $Version) { $Version = "0.1.0" }
$ArchTag = "x64"
$RustArch = "x86_64-pc-windows-msvc"
if ($env:PROCESSOR_ARCHITECTURE -eq "ARM64" -or $env:PROCESSOR_ARCHITEW6432 -eq "ARM64") {
    $ArchTag = "arm64"
    $RustArch = "aarch64-pc-windows-msvc"
}

function Find-Qt {
    param([string]$Hint)
    $candidates = @()
    if ($Hint) { $candidates += $Hint }
    if ($env:QTDIR) { $candidates += $env:QTDIR }
    $candidates += "D:\Qt\6.12.1\msvc2022_64"
    foreach ($c in $candidates) {
        if ($c -and (Test-Path (Join-Path $c "bin\windeployqt.exe"))) { return (Resolve-Path $c).Path }
    }
    throw "Qt 6 MSVC kit not found. Pass -QtDir or set QTDIR."
}

$Running = @(Get-Process -Name wechat-ui, wechat-core, wechat-server -ErrorAction SilentlyContinue)
if ($Running.Count -gt 0) {
    $names = ($Running | Select-Object -ExpandProperty ProcessName -Unique) -join ", "
    throw "检测到正在运行的进程：$names。请先关闭客户端和服务端，再重新打包。"
}

if (-not $SkipRust) {
    $cargoArgs = @("build", "--workspace")
    if ($Configuration -eq "Release") { $cargoArgs += "--release" }
    if ($Offline) { $cargoArgs += "--offline" }
    Write-Host "==> cargo $($cargoArgs -join ' ')" -ForegroundColor Cyan
    Push-Location $Root
    try { & cargo @cargoArgs; if ($LASTEXITCODE -ne 0) { throw "cargo build failed" } }
    finally { Pop-Location }
}

$RustProfile = if ($Configuration -eq "Release") { "release" } else { "debug" }
$CoreExe = Join-Path $Root "target\$RustProfile\core-daemon.exe"
$RelayExe = Join-Path $Root "target\$RustProfile\relay-server.exe"
foreach ($p in @($CoreExe, $RelayExe)) {
    if (-not (Test-Path $p)) { throw "Missing Rust binary: $p (build without -SkipRust)" }
}

$Qt = Find-Qt -Hint $QtDir
$BuildDir = Join-Path $Root "client-qt\build-$($Configuration.ToLower())"
if (-not $SkipUi) {
    Write-Host "==> configure Qt client ($Configuration)" -ForegroundColor Cyan
    if (-not (Test-Path (Join-Path $BuildDir "CMakeCache.txt"))) {
        & cmake -S (Join-Path $Root "client-qt") -B $BuildDir -DCMAKE_PREFIX_PATH="$Qt"
        if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
    }
    & cmake --build $BuildDir --config $Configuration --target wechat-ui
    if ($LASTEXITCODE -ne 0) { throw "Qt client build failed" }
}
$UiExe = Join-Path $BuildDir "$Configuration\wechat-ui.exe"
if (-not (Test-Path $UiExe)) { $UiExe = Join-Path $BuildDir "wechat-ui.exe" }
if (-not (Test-Path $UiExe)) { throw "Missing Qt client binary: $UiExe" }

$DistRoot = Join-Path $Root "dist"
New-Item -ItemType Directory -Force -Path $DistRoot | Out-Null

# Remove the old combined layout so only client/server packages remain.
$LegacyDir = Join-Path $DistRoot "LanWeChat"
if (Test-Path $LegacyDir) { Remove-Item -LiteralPath $LegacyDir -Recurse -Force }
$LegacyZip = Join-Path $DistRoot "LanWeChat-$Version-windows-x64.zip"
if (Test-Path $LegacyZip) { Remove-Item -LiteralPath $LegacyZip -Force }
$LegacySetup = Join-Path $DistRoot "LanWeChat-Setup-$Version-x64.exe"
if (Test-Path $LegacySetup) { Remove-Item -LiteralPath $LegacySetup -Force }

$BuiltAt = (Get-Date).ToUniversalTime().ToString("o")

# ---------------------------------------------------------------------------
# Client package: UI + local core + Qt runtime
# ---------------------------------------------------------------------------
$ClientDir = Join-Path $DistRoot "LanWeChat-Client"
if (Test-Path $ClientDir) { Remove-Item -LiteralPath $ClientDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $ClientDir | Out-Null

Copy-Item -LiteralPath $UiExe -Destination (Join-Path $ClientDir "wechat-ui.exe")
Copy-Item -LiteralPath $CoreExe -Destination (Join-Path $ClientDir "wechat-core.exe")
Copy-Item -LiteralPath (Join-Path $Root "deploy\icons\lanwechat.ico") -Destination $ClientDir
foreach ($doc in @("README.md", "ARCHITECTURE.md", "PROGRESS.md", "OPTIMIZATION.md")) {
    $src = Join-Path $Root $doc
    if (Test-Path $src) { Copy-Item -LiteralPath $src -Destination $ClientDir }
}

$cfgFlag = if ($Configuration -eq "Release") { "--release" } else { "--debug" }
$Windeploy = Join-Path $Qt "bin\windeployqt.exe"
Write-Host "==> windeployqt client ($cfgFlag)" -ForegroundColor Cyan
# Native tools (e.g. windeployqt's optional dxcompiler warning) can write to
# stderr; treat only the process exit code as failure instead of letting
# $ErrorActionPreference = "Stop" abort the deployment.
$prevEap = $ErrorActionPreference
$ErrorActionPreference = "Continue"
& $Windeploy $cfgFlag --no-translations --compiler-runtime --qmldir (Join-Path $Root "client-qt\qml") --dir $ClientDir (Join-Path $ClientDir "wechat-ui.exe")
$wdeployExit = $LASTEXITCODE
$ErrorActionPreference = $prevEap
if ($wdeployExit -ne 0) { throw "windeployqt failed ($wdeployExit)" }

$ClientInfo = [ordered]@{
    product = "LAN WECHAT"
    package = "client"
    version = $Version
    configuration = $Configuration
    arch = $RustArch
    qt = (Split-Path $Qt -Leaf)
    built_at = $BuiltAt
}
$ClientInfo | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $ClientDir "build-info.json") -Encoding UTF8

# ---------------------------------------------------------------------------
# Server package: relay only, no Qt, with startup commands
# ---------------------------------------------------------------------------
$ServerDir = Join-Path $DistRoot "LanWeChat-Server"
$ServerData = Join-Path $ServerDir "server-data"
if (Test-Path $ServerDir) {
    # Keep the live data directory; replace only program files and docs.
    Get-ChildItem -LiteralPath $ServerDir -Force |
        Where-Object { $_.Name -ne "server-data" } |
        ForEach-Object { Remove-Item -LiteralPath $_.FullName -Recurse -Force }
} else {
    New-Item -ItemType Directory -Force -Path $ServerDir | Out-Null
}
if ((Test-Path $ServerData) -and -not (Test-Path -PathType Container $ServerData)) {
    throw "server-data exists but is not a directory: $ServerData"
}
New-Item -ItemType Directory -Force -Path $ServerData | Out-Null

Copy-Item -LiteralPath $RelayExe -Destination (Join-Path $ServerDir "wechat-server.exe")
$ServerAssetDir = Join-Path $Root "deploy\server"
foreach ($name in @(
    "start-server.cmd",
    "start-server.ps1",
    "start-server-no-mdns.cmd",
    "start-server-debug.cmd",
    "SERVER-README.md"
)) {
    $src = Join-Path $ServerAssetDir $name
    if (-not (Test-Path $src)) { throw "Missing server package asset: $src" }
    Copy-Item -LiteralPath $src -Destination $ServerDir
}
foreach ($doc in @("README.md", "ARCHITECTURE.md")) {
    $src = Join-Path $Root $doc
    if (Test-Path $src) { Copy-Item -LiteralPath $src -Destination $ServerDir }
}

# Windows PowerShell 5.1 parses BOM-less .ps1 as GBK, which breaks Chinese
# messages in the launcher. Normalize every packaged script to UTF-8 with BOM.
foreach ($ps1 in Get-ChildItem -LiteralPath $ServerDir -Filter "*.ps1" -File) {
    $bytes = [System.IO.File]::ReadAllBytes($ps1.FullName)
    $hasBom = $bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF
    if (-not $hasBom) {
        $text = [System.Text.Encoding]::UTF8.GetString($bytes)
        [System.IO.File]::WriteAllText($ps1.FullName, $text, (New-Object System.Text.UTF8Encoding($true)))
        Write-Host "==> added UTF-8 BOM to $($ps1.Name)"
    }
}

$ServerInfo = [ordered]@{
    product = "LAN WECHAT"
    package = "server"
    version = $Version
    configuration = $Configuration
    arch = $RustArch
    default_data_dir = "server-data"
    built_at = $BuiltAt
}
$ServerInfo | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $ServerDir "build-info.json") -Encoding UTF8

# ---------------------------------------------------------------------------
# Separate archives. server-data is deliberately excluded.
# ---------------------------------------------------------------------------
$ClientZip = Join-Path $DistRoot "LanWeChat-Client-$Version-windows-$ArchTag.zip"
$ServerZip = Join-Path $DistRoot "LanWeChat-Server-$Version-windows-$ArchTag.zip"
foreach ($zip in @($ClientZip, $ServerZip)) {
    if (Test-Path $zip) { Remove-Item -LiteralPath $zip -Force }
}

Write-Host "==> zip client $ClientZip" -ForegroundColor Cyan
Compress-Archive -Path $ClientDir -DestinationPath $ClientZip -CompressionLevel Optimal

Write-Host "==> zip server $ServerZip" -ForegroundColor Cyan
$ServerItems = @(
    Get-ChildItem -LiteralPath $ServerDir -Force |
        Where-Object { $_.Name -ne "server-data" } |
        Select-Object -ExpandProperty FullName
)
if ($ServerItems.Count -eq 0) { throw "Server package is empty: $ServerDir" }
Compress-Archive -Path $ServerItems -DestinationPath $ServerZip -CompressionLevel Optimal

if (-not $SkipInstaller) {
    $IsccCandidates = @(
        $env:INNO_SETUP_HOME,
        "C:\Program Files (x86)\Inno Setup 6",
        "C:\Program Files\Inno Setup 6",
        (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6")
    ) | Where-Object { $_ }
    $Iscc = $null
    foreach ($c in $IsccCandidates) {
        $p = Join-Path $c "ISCC.exe"
        if (Test-Path $p) { $Iscc = $p; break }
    }
    if (-not $Iscc) { $cmd = Get-Command iscc.exe -ErrorAction SilentlyContinue; if ($cmd) { $Iscc = $cmd.Source } }
    if ($Iscc) {
        Write-Host "==> Inno Setup: client only ($Iscc)" -ForegroundColor Cyan
        & $Iscc "/DAppVersion=$Version" "/DAppArch=$ArchTag" "/DSourceDir=$ClientDir" (Join-Path $Root "deploy\inno\lanwechat.iss")
        if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed" }
    } else {
        Write-Warning "Inno Setup 6 not found; skipped client installer. Install from https://jrsoftware.org/isinfo.php or pass -SkipInstaller."
    }
}

Write-Host ""
Write-Host "Client  : $ClientDir" -ForegroundColor Green
Write-Host "Server  : $ServerDir" -ForegroundColor Green
Write-Host "ClientZip: $ClientZip" -ForegroundColor Green
Write-Host "ServerZip: $ServerZip" -ForegroundColor Green
Write-Host "Server data (not zipped): $ServerData" -ForegroundColor Yellow
