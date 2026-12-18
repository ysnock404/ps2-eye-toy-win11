param([switch]$BuildOnly)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Project = Join-Path $Root "eyetoy-winusb-cpp"
$Exe = Join-Path $Project "build\eyetoy_winusb.exe"
$WriterExe = Join-Path $Project "build\obs_virtualcam_writer.exe"
$FfmpegExe = Join-Path $Root "tools\ffmpeg-8.1-essentials_build\bin\ffmpeg.exe"
$Ps2CameraClsid = "HKLM:\SOFTWARE\Classes\CLSID\{59B0D49F-2A5E-4D7A-B252-36FA4A0D14E7}"
$Ps2CameraInstaller = Join-Path $Root "scripts\Install-Ps2EyeToyVirtualCamera.ps1"
$EnsureZadig = Join-Path $Root "scripts\Ensure-Zadig.ps1"
$StopScript = Join-Path $Root "scripts\Stop-EyeToyCamera.ps1"

function Get-VideoInterface {
    Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue |
        Where-Object { $_.InstanceId -like 'USB\VID_054C&PID_0155&MI_00*' } |
        Select-Object -First 1
}

function Get-VideoService {
    $dev = Get-VideoInterface
    if (-not $dev) {
        return $null
    }
    $prop = Get-PnpDeviceProperty -InstanceId $dev.InstanceId -KeyName 'DEVPKEY_Device_Service' -ErrorAction SilentlyContinue
    if ($prop) { return [string]$prop.Data }
    return $null
}

Write-Host "== PS2 EyeToy Namtai OBS camera installer =="
Write-Host "Workspace: $Root"
Write-Host ""

if (-not (Test-Path $Project)) {
    throw "Missing project folder: $Project"
}

if (-not (Test-Path $Exe) -or -not (Test-Path $WriterExe)) {
    Write-Host "Building native tools..."
    & (Join-Path $Project "build-portable.cmd")
    if ($LASTEXITCODE -ne 0) {
        throw "Build failed."
    }
} else {
    Write-Host "Native tools already exist."
}

& "$PSScriptRoot\Ensure-EyeToyDependency.ps1" -Name FFmpeg

# Fail on missing runtime DLLs before stopping a stream or requesting elevation.
foreach ($Tool in @($Exe, $WriterExe)) {
    & $Tool --help | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Cannot run $Tool (exit $LASTEXITCODE). See docs\TROUBLESHOOTING.md." }
}
& $FfmpegExe -version | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Cannot run $FfmpegExe (exit $LASTEXITCODE)." }
if ($BuildOnly) {
    Write-Host "Build check OK. No driver or camera registration changes were made."
    return
}

if (Test-Path $StopScript) {
    Write-Host "Stopping any running PS2 EyeToy pipeline..."
    & $StopScript
}

if (-not (Test-Path $Ps2CameraClsid)) {
    Write-Host ""
    Write-Host "Installing PS2 EyeToy Camera DirectShow device..."
    $obsProc = Get-Process obs64, obs, obs32 -ErrorAction SilentlyContinue
    if ($obsProc) {
        Write-Warning "OBS is open. If the generated camera DLL must be replaced, close OBS and run install.bat again."
    }
    if (-not (Test-Path $Ps2CameraInstaller)) {
        throw "Missing installer script: $Ps2CameraInstaller"
    }

    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    $isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

    if ($isAdmin) {
        & $Ps2CameraInstaller
    } else {
        Write-Host "A UAC prompt will open. Approve it to register the camera device."
        Start-Process -FilePath "powershell.exe" `
            -Verb RunAs `
            -ArgumentList @(
                "-NoProfile",
                "-ExecutionPolicy", "Bypass",
                "-File", "`"$Ps2CameraInstaller`""
            ) `
            -Wait
    }

    if (-not (Test-Path $Ps2CameraClsid)) {
        throw "PS2 EyeToy Camera is still not registered."
    }
}

$service = Get-VideoService
if (-not $service) {
    Write-Warning "EyeToy video interface not found. Plug the camera in and run install.bat again."
    exit 1
}

if ($service -ne "WinUSB") {
    Write-Host ""
    Write-Host "The EyeToy video interface is still using: $service"
    Write-Host "Zadig will open now. In Zadig:"
    Write-Host "  1. Options > List All Devices"
    Write-Host "  2. Select the EyeToy Interface 0 / MI_00 entry"
    Write-Host "  3. Replace OM0530/libusbK/etc. with WinUSB"
    Write-Host "  4. Do NOT replace MI_01 / USB Audio"
    Write-Host ""

    if (-not (Test-Path $EnsureZadig)) {
        throw "Missing Zadig helper: $EnsureZadig"
    }

    $Zadig = (& $EnsureZadig | Select-Object -Last 1)
    Start-Process -FilePath $Zadig
    Read-Host "Press Enter here after Zadig finishes Replace Driver"

    $service = Get-VideoService
    if ($service -ne "WinUSB") {
        throw "Video interface is still not WinUSB. Current service: $service"
    }
}

Write-Host "WinUSB is installed on Interface 0 / MI_00."
Write-Host "Testing descriptors..."
& (Join-Path $Project "descriptors.cmd")
if ($LASTEXITCODE -ne 0) {
    throw "Descriptor test failed. Re-check Zadig: use Interface 0 / MI_00 with WinUSB."
}

Write-Host ""
Write-Host "Install OK."
Write-Host "Next: run start-camera.bat"
