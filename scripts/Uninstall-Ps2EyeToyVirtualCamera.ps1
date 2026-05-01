$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Project = Join-Path $Root "eyetoy-winusb-cpp"
$BuildDir = Join-Path $Project "build"
$CameraDir = Join-Path $BuildDir "ps2-eyetoy-virtualcam"

$Target64 = Join-Path $CameraDir "ps2-eyetoy-virtualcam-module64.dll"
$Target32 = Join-Path $CameraDir "ps2-eyetoy-virtualcam-module32.dll"
$NewGuid = [Guid]"59B0D49F-2A5E-4D7A-B252-36FA4A0D14E7"
$GuidText = $NewGuid.Guid.ToUpperInvariant()

$RegistryKeys = @(
    "HKLM:\SOFTWARE\Classes\CLSID\{$GuidText}",
    "HKLM:\SOFTWARE\Classes\WOW6432Node\CLSID\{$GuidText}",
    "HKLM:\SOFTWARE\Classes\CLSID\{860BB310-5D01-11D0-BD3B-00A0C911CE86}\Instance\{$GuidText}",
    "HKLM:\SOFTWARE\Classes\WOW6432Node\CLSID\{860BB310-5D01-11D0-BD3B-00A0C911CE86}\Instance\{$GuidText}"
)

function Test-Admin {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Invoke-Regsvr32Unregister {
    param(
        [string]$Regsvr32,
        [string]$DllPath,
        [string]$Label
    )

    if (-not (Test-Path $DllPath)) {
        Write-Host "$Label DirectShow module was not generated, skipping."
        return
    }

    Write-Host "Unregistering $Label DirectShow module..."
    $process = Start-Process -FilePath $Regsvr32 `
        -ArgumentList @("/u", "/s", "`"$DllPath`"") `
        -WindowStyle Hidden `
        -PassThru `
        -Wait

    if ($null -ne $process.ExitCode -and $process.ExitCode -ne 0) {
        Write-Warning "$Label regsvr32 unregister returned exit code $($process.ExitCode). Registry cleanup will still run."
    }
}

function Remove-RegistryKeyIfPresent {
    param([string]$Path)

    if (Test-Path $Path) {
        Remove-Item -LiteralPath $Path -Recurse -Force
        Write-Host "Removed registry key: $Path"
    }
}

function Remove-GeneratedCameraDirectory {
    if (-not (Test-Path $CameraDir)) {
        return
    }

    $resolvedCameraDir = (Resolve-Path -LiteralPath $CameraDir).Path
    $resolvedBuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
    if (-not $resolvedCameraDir.StartsWith($resolvedBuildDir, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to remove unexpected generated camera directory: $resolvedCameraDir"
    }

    try {
        Remove-Item -LiteralPath $CameraDir -Recurse -Force -ErrorAction Stop
        Write-Host "Removed generated virtual camera DLL folder: $CameraDir"
    } catch {
        Write-Warning "Could not remove generated DLL folder. Close OBS and any camera apps, then delete it manually or run uninstall.bat again: $CameraDir"
    }
}

if (-not (Test-Admin)) {
    throw "Administrator rights are required to unregister PS2 EyeToy Camera."
}

Invoke-Regsvr32Unregister `
    -Regsvr32 "$env:windir\System32\regsvr32.exe" `
    -DllPath $Target64 `
    -Label "64-bit"

Invoke-Regsvr32Unregister `
    -Regsvr32 "$env:windir\SysWOW64\regsvr32.exe" `
    -DllPath $Target32 `
    -Label "32-bit"

foreach ($key in $RegistryKeys) {
    Remove-RegistryKeyIfPresent -Path $key
}

Remove-GeneratedCameraDirectory

Write-Host "PS2 EyeToy Camera unregistered."
