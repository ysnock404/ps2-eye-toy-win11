$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$StopScript = Join-Path $Root "scripts\Stop-EyeToyCamera.ps1"
$VirtualCameraUninstaller = Join-Path $Root "scripts\Uninstall-Ps2EyeToyVirtualCamera.ps1"
$Ps2CameraClsid = "HKLM:\SOFTWARE\Classes\CLSID\{59B0D49F-2A5E-4D7A-B252-36FA4A0D14E7}"

function Test-Admin {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

Write-Host "== PS2 EyeToy Camera uninstaller =="
Write-Host "Workspace: $Root"
Write-Host ""

if (Test-Path $StopScript) {
    Write-Host "Stopping camera pipeline..."
    & $StopScript
    Write-Host ""
}

if (-not (Test-Path $VirtualCameraUninstaller)) {
    throw "Missing uninstaller script: $VirtualCameraUninstaller"
}

if (Test-Admin) {
    & $VirtualCameraUninstaller
} else {
    Write-Host "A UAC prompt will open. Approve it to unregister PS2 EyeToy Camera."
    $process = Start-Process -FilePath "powershell.exe" `
        -Verb RunAs `
        -ArgumentList @(
            "-NoProfile",
            "-ExecutionPolicy", "Bypass",
            "-File", "`"$VirtualCameraUninstaller`""
        ) `
        -PassThru `
        -Wait

    if ($process.ExitCode -ne 0) {
        throw "Elevated uninstaller failed with exit code $($process.ExitCode)."
    }
}

Write-Host ""
if (Test-Path $Ps2CameraClsid) {
    Write-Warning "PS2 EyeToy Camera still appears registered. Close OBS/other camera apps and run uninstall.bat again as Administrator."
    exit 1
}

Write-Host "Uninstall OK."
Write-Host "Note: the EyeToy USB MI_00 interface is left on WinUSB. This script only removes the PS2 EyeToy DirectShow camera registration."
