param(
    [Alias("MaxFps")]
    [int]$Fps = 30,
    [int]$Width = 320,
    [int]$Height = 240,
    [int]$OutputWidth = 640,
    [int]$OutputHeight = 480,
    [int]$Frames = 0,
    [int]$TransferCount = 32,
    [int]$PacketsPerTransfer = 16,
    [double]$Brightness = 0.0,
    [double]$Contrast = 1.0,
    [double]$Saturation = 1.0,
    [double]$Gamma = 1.0,
    [switch]$Mirror,
    [string]$Url = "udp://127.0.0.1:5010?pkt_size=1316&localport=5011"
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Project = Join-Path $Root "eyetoy-winusb-cpp"
$StateDir = Join-Path $Project "runtime"
$PidFile = Join-Path $StateDir "camera.pid"
$PipePidFile = Join-Path $StateDir "virtualcam-pipeline.pid"
$WatchPidFile = Join-Path $StateDir "watchdog.pid"
$LogFile = Join-Path $StateDir "camera.log"
$ErrFile = Join-Path $StateDir "camera.err.log"
$PipeLogFile = Join-Path $StateDir "virtualcam-pipeline.log"
$PipeErrFile = Join-Path $StateDir "virtualcam-pipeline.err.log"
$WatchLogFile = Join-Path $StateDir "watchdog.log"
$WatchErrFile = Join-Path $StateDir "watchdog.err.log"
$Exe = Join-Path $Project "build\eyetoy_winusb.exe"
$WriterExe = Join-Path $Project "build\obs_virtualcam_writer.exe"
$FfmpegExe = Join-Path $Root "tools\ffmpeg-8.1-essentials_build\bin\ffmpeg.exe"
$WatcherScript = Join-Path $Root "scripts\Watch-EyeToyCamera.ps1"
$ImageConfigPath = Join-Path $Root "config\camera-settings.json"
$Ps2CameraName = "PS2 EyeToy Camera"
$Ps2CameraClsid = "HKLM:\SOFTWARE\Classes\CLSID\{59B0D49F-2A5E-4D7A-B252-36FA4A0D14E7}"

New-Item -ItemType Directory -Force -Path $StateDir | Out-Null

foreach ($path in @($Exe, $WriterExe, $FfmpegExe, $WatcherScript)) {
    if (-not (Test-Path $path)) {
        throw "Missing required file: $path. Run install.bat first."
    }
}

if (-not (Test-Path $Ps2CameraClsid)) {
    throw "PS2 EyeToy Camera is not registered yet. Run install.bat as Administrator once."
}

foreach ($file in @($WatchPidFile, $PidFile)) {
    if (Test-Path $file) {
        try {
            $oldPid = [int](Get-Content -LiteralPath $file -Raw)
            $oldProc = Get-Process -Id $oldPid -ErrorAction SilentlyContinue
            if ($oldProc) {
                Write-Output "EyeToy virtual camera is already running. PID: $oldPid"
                Write-Output "In OBS use: Video Capture Device > $Ps2CameraName"
                exit 0
            }
        } catch {
        }
        Remove-Item -LiteralPath $file -Force -ErrorAction SilentlyContinue
    }
}

if (Test-Path $ImageConfigPath) {
    $imageConfig = Get-Content -Raw -LiteralPath $ImageConfigPath | ConvertFrom-Json
    if (($imageConfig.PSObject.Properties.Name -contains "brightness") -and
        -not $PSBoundParameters.ContainsKey("Brightness")) {
        $Brightness = [double]$imageConfig.brightness
    }
    if (($imageConfig.PSObject.Properties.Name -contains "contrast") -and
        -not $PSBoundParameters.ContainsKey("Contrast")) {
        $Contrast = [double]$imageConfig.contrast
    }
    if (($imageConfig.PSObject.Properties.Name -contains "saturation") -and
        -not $PSBoundParameters.ContainsKey("Saturation")) {
        $Saturation = [double]$imageConfig.saturation
    }
    if (($imageConfig.PSObject.Properties.Name -contains "gamma") -and
        -not $PSBoundParameters.ContainsKey("Gamma")) {
        $Gamma = [double]$imageConfig.gamma
    }
    if (($imageConfig.PSObject.Properties.Name -contains "mirror") -and
        -not $PSBoundParameters.ContainsKey("Mirror")) {
        $Mirror = [bool]$imageConfig.mirror
    }
}

$watchArgs = @(
    "-NoProfile",
    "-ExecutionPolicy", "Bypass",
    "-File", ('"' + $WatcherScript + '"'),
    "-Fps", [string]$Fps,
    "-Width", [string]$Width,
    "-Height", [string]$Height,
    "-OutputWidth", [string]$OutputWidth,
    "-OutputHeight", [string]$OutputHeight,
    "-Frames", [string]$Frames,
    "-TransferCount", [string]$TransferCount,
    "-PacketsPerTransfer", [string]$PacketsPerTransfer,
    "-Brightness", [string]$Brightness,
    "-Contrast", [string]$Contrast,
    "-Saturation", [string]$Saturation,
    "-Gamma", [string]$Gamma,
    "-Url", $Url
)
if ($Mirror) {
    $watchArgs += "-Mirror"
}

$watchProc = Start-Process -FilePath "powershell.exe" `
    -ArgumentList $watchArgs `
    -WorkingDirectory $Root `
    -WindowStyle Hidden `
    -RedirectStandardOutput $WatchLogFile `
    -RedirectStandardError $WatchErrFile `
    -PassThru

[System.IO.File]::WriteAllText($WatchPidFile, [string]$watchProc.Id, [System.Text.Encoding]::ASCII)
Start-Sleep -Seconds 5

$capturePid = if (Test-Path $PidFile) { (Get-Content -LiteralPath $PidFile -Raw).Trim() } else { "starting" }
$pipelinePid = if (Test-Path $PipePidFile) { (Get-Content -LiteralPath $PipePidFile -Raw).Trim() } else { "starting" }

Write-Output "EyeToy virtual camera started."
Write-Output "Watchdog PID: $($watchProc.Id)"
Write-Output "Capture PID: $capturePid"
Write-Output "Virtual camera pipeline PID: $pipelinePid"
Write-Output "Capture mode: ${Width}x${Height}"
Write-Output "USB buffering: ${TransferCount} transfers x ${PacketsPerTransfer} packets"
Write-Output "Camera device output: ${Ps2CameraName}, ${OutputWidth}x${OutputHeight} @ ${Fps} fps"
Write-Output "Image settings: brightness=$Brightness contrast=$Contrast saturation=$Saturation gamma=$Gamma mirror=$Mirror"
Write-Output "Auto-restart: enabled if the decoder stalls"
Write-Output ""
Write-Output "In OBS:"
Write-Output "  1. Add Source > Video Capture Device"
Write-Output "  2. Select $Ps2CameraName"
Write-Output "  3. Use 640x480 / 30 fps if OBS asks for a mode"
Write-Output ""
Write-Output "Logs:"
Write-Output $LogFile
Write-Output $PipeErrFile
Write-Output $WatchLogFile
