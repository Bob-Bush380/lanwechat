# Enable Hyper-V for HarmonyOS/DevEco emulator (ErrorCode 00801001).
# MUST be run as Administrator: right-click -> Run with PowerShell (as admin).
# After it completes, REBOOT the PC, then start the DevEco emulator again.
$ErrorActionPreference = 'Stop'

function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $p = New-Object Security.Principal.WindowsPrincipal($id)
    return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

if (-not (Test-Admin)) {
    Write-Host "NOT running as Administrator. Requesting elevation..." -ForegroundColor Yellow
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = "powershell.exe"
    $psi.Arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$($MyInvocation.MyCommand.Path)`""
    $psi.Verb = "runas"
    try {
        [System.Diagnostics.Process]::Start($psi) | Out-Null
    } catch {
        Write-Host "Elevation cancelled. Please right-click this file and choose 'Run as Administrator'." -ForegroundColor Red
        exit 1
    }
    exit 0
}

Write-Host "=== Enabling Hyper-V features ===" -ForegroundColor Cyan
$features = @(
    'Microsoft-Hyper-V-All',
    'Microsoft-Hyper-V',
    'Microsoft-Hyper-V-Tools-All',
    'Microsoft-Hyper-V-Management-PowerShell',
    'Microsoft-Hyper-V-Hypervisor',
    'Microsoft-Hyper-V-Services',
    'VirtualMachinePlatform',
    'WindowsHypervisorPlatform'
)

foreach ($f in $features) {
    $state = (Get-WindowsOptionalFeature -Online -FeatureName $f -ErrorAction SilentlyContinue).State
    if ($state -eq 'Enabled') {
        Write-Host "  [skip] $f already enabled"
        continue
    }
    Write-Host "  [enable] $f ..."
    try {
        Enable-WindowsOptionalFeature -Online -FeatureName $f -All -NoRestart -ErrorAction Stop | Out-Null
    } catch {
        # Some features (e.g. WindowsHypervisorPlatform) do not exist as a
        # separate feature on every Windows 11 build; ignore unknown-name errors.
        if ($_.Exception.Message -match '未知|unknown|not recognized') {
            Write-Host "    [note] feature name not present on this build; skipped"
        } else {
            throw
        }
    }
}

Write-Host ""
Write-Host "=== Current state ===" -ForegroundColor Cyan
foreach ($f in $features) {
    $state = (Get-WindowsOptionalFeature -Online -FeatureName $f -ErrorAction SilentlyContinue).State
    Write-Host ("  {0,-46} {1}" -f $f, $state)
}

Write-Host ""
Write-Host "DONE. Please REBOOT the PC, then start the DevEco emulator again." -ForegroundColor Green
Write-Host "After reboot, verify: hdc list targets (should show the emulator)."
