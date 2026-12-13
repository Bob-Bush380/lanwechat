#requires -Version 5.1
<#
.SYNOPSIS
  Build and package LAN WECHAT for Windows x86_64.
.DESCRIPTION
  Produces dist\LanWeChat (green/portable layout) and, when Inno Setup is
  installed, dist\LanWeChat-Setup-<version>-x64.exe.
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

function Find-Qt {
    param([string]$Hint)
    $candidates = @()
    if ($Hint) { $candidates += $Hint }
    if ($env:QTDIR) { $candidates += $env:QTDIR }
    $candidates += "D:\Qt\6.8.3\msvc2022_64"
    foreach ($c in $candidates) {
        if ($c -and (Test-Path (Join-Path $c "bin\windeployqt.exe"))) { return (Resolve-Path $c).Path }
    }
    throw "Qt 6 MSVC kit not found. Pass -QtDir or set QTDIR."
}

if (-not $SkipRust) {
    $cargoArgs = @("build", "-p", "core-daemon", "-p", "relay-server")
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
$AppDir = Join-Path $DistRoot "LanWeChat"
if (Test-Path $AppDir) { Remove-Item -LiteralPath $AppDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $AppDir | Out-Null

Copy-Item -LiteralPath $UiExe -Destination (Join-Path $AppDir "wechat-ui.exe")
Copy-Item -LiteralPath $CoreExe -Destination (Join-Path $AppDir "wechat-core.exe")
Copy-Item -LiteralPath $RelayExe -Destination (Join-Path $AppDir "wechat-server.exe")
Copy-Item -LiteralPath (Join-Path $Root "deploy\icons\lanwechat.ico") -Destination $AppDir
foreach ($doc in @("README.md", "ARCHITECTURE.md", "PROGRESS.md", "OPTIMIZATION.md")) {
    $src = Join-Path $Root $doc
    if (Test-Path $src) { Copy-Item -LiteralPath $src -Destination $AppDir }
}

$cfgFlag = if ($Configuration -eq "Release") { "--release" } else { "--debug" }
$Windeploy = Join-Path $Qt "bin\windeployqt.exe"
Write-Host "==> windeployqt ($cfgFlag)" -ForegroundColor Cyan
& $Windeploy $cfgFlag --no-translations --compiler-runtime --dir $AppDir (Join-Path $AppDir "wechat-ui.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

$Info = @{
    product = "LAN WECHAT"
    version = $Version
    configuration = $Configuration
    arch = "x86_64-pc-windows-msvc"
    qt = (Split-Path $Qt -Leaf)
    built_at = (Get-Date).ToUniversalTime().ToString("o")
} | ConvertTo-Json
Set-Content -LiteralPath (Join-Path $AppDir "build-info.json") -Value $Info -Encoding UTF8

$Zip = Join-Path $DistRoot "LanWeChat-$Version-windows-x64.zip"
if (Test-Path $Zip) { Remove-Item -LiteralPath $Zip -Force }
Write-Host "==> zip $Zip" -ForegroundColor Cyan
Compress-Archive -Path $AppDir -DestinationPath $Zip -CompressionLevel Optimal

if (-not $SkipInstaller) {
    $IsccCandidates = @(
        $env:INNO_SETUP_HOME,
        "C:\Program Files (x86)\Inno Setup 6",
        "C:\Program Files\Inno Setup 6"
    ) | Where-Object { $_ }
    $Iscc = $null
    foreach ($c in $IsccCandidates) {
        $p = Join-Path $c "ISCC.exe"
        if (Test-Path $p) { $Iscc = $p; break }
    }
    if (-not $Iscc) { $cmd = Get-Command iscc.exe -ErrorAction SilentlyContinue; if ($cmd) { $Iscc = $cmd.Source } }
    if ($Iscc) {
        Write-Host "==> Inno Setup: $Iscc" -ForegroundColor Cyan
        & $Iscc "/DAppVersion=$Version" "/DSourceDir=$AppDir" (Join-Path $Root "deploy\inno\lanwechat.iss")
        if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed" }
    } else {
        Write-Warning "Inno Setup 6 not found; skipped installer. Install from https://jrsoftware.org/isinfo.php or pass -SkipInstaller."
    }
}

Write-Host ""
Write-Host "Portable: $AppDir" -ForegroundColor Green
Write-Host "Archive : $Zip" -ForegroundColor Green
