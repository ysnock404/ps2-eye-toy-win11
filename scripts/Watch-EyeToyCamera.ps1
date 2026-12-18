param(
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
    [string]$Url = "udp://127.0.0.1:5010?pkt_size=1316&localport=5011",
    [int]$StallSeconds = 8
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
$Exe = Join-Path $Project "build\eyetoy_winusb.exe"
$WriterExe = Join-Path $Project "build\obs_virtualcam_writer.exe"
$BuildDir = Join-Path $Project "build"
$Tools = Join-Path $Root "tools\portable-build"
$FfmpegExe = Join-Path $Root "tools\ffmpeg-8.1-essentials_build\bin\ffmpeg.exe"
$ImageConfigPath = Join-Path $Root "config\camera-settings.json"
$RuntimeDir = Join-Path $StateDir "runtime"
$MpegFramePath = Join-Path (Join-Path $RuntimeDir "runtime") "frame.m2v"
$Ps2CameraMapping = "PS2EyeToyCamVideo"
$StartupGraceSeconds = [Math]::Max(30, $StallSeconds + 20)

New-Item -ItemType Directory -Force -Path $StateDir, $RuntimeDir | Out-Null
[System.IO.File]::WriteAllText($WatchPidFile, [string]$PID, [System.Text.Encoding]::ASCII)

$env:PATH = @(
    $BuildDir,
    (Join-Path $Tools "libusb\VS2022\MS64\dll"),
    (Join-Path $Tools "opencv\opencv\build\x64\vc16\bin"),
    $env:PATH
) -join ';'

function Write-WatchLog {
    param([string]$Message)
    $stamp = Get-Date -Format "yyyy-MM-dd HH:mm:ss"
    Write-Output "[$stamp] $Message"
}

function Write-PidFile {
    param(
        [string]$Path,
        [int]$ProcessId
    )
    [System.IO.File]::WriteAllText($Path, [string]$ProcessId, [System.Text.Encoding]::ASCII)
}

function Format-FilterNumber {
    param([double]$Value)
    return $Value.ToString("0.###", [System.Globalization.CultureInfo]::InvariantCulture)
}

function Get-VideoFilter {
    $filters = @("scale=${OutputWidth}:${OutputHeight}:flags=bicubic")
    $filters += "eq=brightness=$(Format-FilterNumber $Brightness):contrast=$(Format-FilterNumber $Contrast):saturation=$(Format-FilterNumber $Saturation):gamma=$(Format-FilterNumber $Gamma)"
    if ($Mirror) {
        $filters += "hflip"
    }
    return ($filters -join ",")
}

function Limit-SettingDouble {
    param(
        [double]$Value,
        [double]$Min,
        [double]$Max
    )
    return [Math]::Min($Max, [Math]::Max($Min, $Value))
}

function Get-ImageConfigWriteUtc {
    $item = Get-Item -LiteralPath $ImageConfigPath -ErrorAction SilentlyContinue
    if ($item) {
        return $item.LastWriteTimeUtc
    }
    return [DateTime]::MinValue
}

function Read-ImageSettings {
    $settings = [ordered]@{
        brightness = [double]$script:Brightness
        contrast = [double]$script:Contrast
        saturation = [double]$script:Saturation
        gamma = [double]$script:Gamma
        mirror = [bool]$script:Mirror
    }

    if (Test-Path $ImageConfigPath) {
        $json = Get-Content -Raw -LiteralPath $ImageConfigPath | ConvertFrom-Json
        if ($json.PSObject.Properties.Name -contains "brightness") {
            $settings.brightness = Limit-SettingDouble -Value ([double]$json.brightness) -Min -1.0 -Max 1.0
        }
        if ($json.PSObject.Properties.Name -contains "contrast") {
            $settings.contrast = Limit-SettingDouble -Value ([double]$json.contrast) -Min 0.1 -Max 3.0
        }
        if ($json.PSObject.Properties.Name -contains "saturation") {
            $settings.saturation = Limit-SettingDouble -Value ([double]$json.saturation) -Min 0.0 -Max 3.0
        }
        if ($json.PSObject.Properties.Name -contains "gamma") {
            $settings.gamma = Limit-SettingDouble -Value ([double]$json.gamma) -Min 0.1 -Max 3.0
        }
        if ($json.PSObject.Properties.Name -contains "mirror") {
            $settings.mirror = [bool]$json.mirror
        }
    }

    return [pscustomobject]$settings
}

function Test-SettingChanged {
    param($Settings)
    return (
        [Math]::Abs(([double]$script:Brightness) - ([double]$Settings.brightness)) -gt 0.0001 -or
        [Math]::Abs(([double]$script:Contrast) - ([double]$Settings.contrast)) -gt 0.0001 -or
        [Math]::Abs(([double]$script:Saturation) - ([double]$Settings.saturation)) -gt 0.0001 -or
        [Math]::Abs(([double]$script:Gamma) - ([double]$Settings.gamma)) -gt 0.0001 -or
        ([bool]$script:Mirror) -ne ([bool]$Settings.mirror)
    )
}

function Apply-ImageSettingsIfChanged {
    $writeUtc = Get-ImageConfigWriteUtc
    if ($writeUtc -le $script:LastImageConfigWriteUtc) {
        return
    }

    try {
        $settings = Read-ImageSettings
    } catch {
        $script:LastImageConfigWriteUtc = $writeUtc
        Write-WatchLog "Ignoring invalid image settings: $($_.Exception.Message)"
        return
    }

    $changed = Test-SettingChanged -Settings $settings
    $script:Brightness = [double]$settings.brightness
    $script:Contrast = [double]$settings.contrast
    $script:Saturation = [double]$settings.saturation
    $script:Gamma = [double]$settings.gamma
    $script:Mirror = [bool]$settings.mirror
    $script:LastImageConfigWriteUtc = $writeUtc

    if ($changed) {
        Restart-PipelineRuntime -Reason "image settings changed"
    }
}

function Get-ProcessFromPidFile {
    param([string]$Path)
    if (-not (Test-Path $Path)) {
        return $null
    }

    try {
        $pidValue = [int](Get-Content -LiteralPath $Path -Raw)
        return Get-Process -Id $pidValue -ErrorAction SilentlyContinue
    } catch {
        return $null
    }
}

function Stop-ProcessFromPidFile {
    param([string]$Path)
    $proc = Get-ProcessFromPidFile -Path $Path
    if ($proc) {
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
        Write-WatchLog "Stopped PID $($proc.Id)"
    }
    Remove-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
}

function Stop-MatchingProcesses {
    param([scriptblock]$Predicate)

    $matches = Get-CimInstance Win32_Process | Where-Object $Predicate
    foreach ($p in $matches) {
        Stop-Process -Id $p.ProcessId -Force -ErrorAction SilentlyContinue
        Write-WatchLog "Stopped $($p.Name) PID $($p.ProcessId)"
    }
}

function Stop-CaptureRuntime {
    Stop-ProcessFromPidFile -Path $PidFile
    Stop-MatchingProcesses {
        ($_.Name -ieq "eyetoy_winusb.exe" -and $_.CommandLine -like "*--mpegts*" -and $_.CommandLine -like "*localport=5011*") -or
        ($_.Name -ieq "ffmpeg.exe" -and $_.CommandLine -like "*localport=5011*") -or
        ($_.Name -ieq "cmd.exe" -and $_.CommandLine -like "*localport=5011*")
    }
    Remove-Item -LiteralPath $MpegFramePath -Force -ErrorAction SilentlyContinue
}

function Archive-CaptureLogs {
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    foreach ($source in @($LogFile, $ErrFile)) {
        $item = Get-Item -LiteralPath $source -ErrorAction SilentlyContinue
        if ($item -and $item.Length -gt 0) {
            $target = Join-Path $StateDir ($item.BaseName + "-" + $stamp + $item.Extension)
            Copy-Item -LiteralPath $source -Destination $target -Force -ErrorAction SilentlyContinue
        }
    }
}

function Stop-PipelineRuntime {
    Stop-ProcessFromPidFile -Path $PipePidFile
    Stop-MatchingProcesses {
        ($_.Name -ieq "obs_virtualcam_writer.exe" -and $_.CommandLine -like "*PS2EyeToyCamVideo*") -or
        ($_.Name -ieq "ffmpeg.exe" -and $_.CommandLine -like "*udp://*5010*") -or
        ($_.Name -ieq "cmd.exe" -and $_.CommandLine -like "*obs_virtualcam_writer*")
    }
}

function Start-PipelineRuntime {
    $receiverUrl = "udp://0.0.0.0:5010?overrun_nonfatal=1&fifo_size=5000000"
    $videoFilter = Get-VideoFilter
    Write-WatchLog "Video filter: $videoFilter"
    $ffmpegCommand = @(
        '"' + $FfmpegExe + '"',
        "-hide_banner",
        "-loglevel error",
        "-fflags +genpts",
        "-analyzeduration 500000",
        "-probesize 2048",
        "-i", '"' + $receiverUrl + '"',
        "-vf", '"' + $videoFilter + '"',
        "-pix_fmt nv12",
        "-f rawvideo",
        "-"
    ) -join ' '
    $writerCommand = @(
        '"' + $WriterExe + '"',
        "--mapping", $Ps2CameraMapping,
        "--width", [string]$OutputWidth,
        "--height", [string]$OutputHeight,
        "--fps", [string]$Fps
    ) -join ' '
    $pipelineCommand = $ffmpegCommand + " | " + $writerCommand

    $proc = Start-Process -FilePath "cmd.exe" `
        -ArgumentList @("/d", "/s", "/c", '"' + $pipelineCommand + '"') `
        -WorkingDirectory $Project `
        -WindowStyle Hidden `
        -RedirectStandardOutput $PipeLogFile `
        -RedirectStandardError $PipeErrFile `
        -PassThru

    Write-PidFile -Path $PipePidFile -ProcessId $proc.Id
    Write-WatchLog "Started virtual camera pipeline PID $($proc.Id)"
}

function Start-CaptureRuntime {
    $args = @(
        "--out", ('"' + $RuntimeDir + '"'),
        "--no-save",
        "--no-preview",
        "--quiet",
        "--width", [string]$Width,
        "--height", [string]$Height,
        "--transfer-count", [string]$TransferCount,
        "--packets-per-transfer", [string]$PacketsPerTransfer,
        "--mpegts", $Url,
        "--ffmpeg", ('"' + $FfmpegExe + '"'),
        "--stream-fps", [string]$Fps,
        "--mpeg-failure-limit", "90"
    )
    if ($Frames -gt 0) {
        $args += @("--frames", [string]$Frames)
    }

    $proc = Start-Process -FilePath $Exe `
        -ArgumentList $args `
        -WorkingDirectory $Project `
        -WindowStyle Hidden `
        -RedirectStandardOutput $LogFile `
        -RedirectStandardError $ErrFile `
        -PassThru

    Write-PidFile -Path $PidFile -ProcessId $proc.Id
    Write-WatchLog "Started EyeToy capture PID $($proc.Id)"
}

function Restart-CaptureRuntime {
    param([string]$Reason)
    Write-WatchLog "Restarting EyeToy capture: $Reason"
    Archive-CaptureLogs
    Stop-CaptureRuntime
    Start-Sleep -Seconds 1
    Start-CaptureRuntime
    $script:LastGoodMpegUtc = $null
    $script:StallChecksAfterUtc = [DateTime]::UtcNow.AddSeconds($StartupGraceSeconds)
}

function Restart-PipelineRuntime {
    param([string]$Reason)
    Write-WatchLog "Restarting virtual camera pipeline: $Reason"
    Stop-PipelineRuntime
    Start-Sleep -Seconds 1
    Start-PipelineRuntime
}

$script:LastGoodMpegUtc = $null
$script:StallChecksAfterUtc = [DateTime]::UtcNow.AddSeconds($StartupGraceSeconds)
$script:LastImageConfigWriteUtc = Get-ImageConfigWriteUtc

Write-WatchLog "EyeToy watchdog starting"
Stop-PipelineRuntime
Stop-CaptureRuntime
Start-PipelineRuntime
Start-Sleep -Seconds 2
Start-CaptureRuntime

try {
    while ($true) {
        Start-Sleep -Seconds 1

        Apply-ImageSettingsIfChanged

        if (-not (Get-ProcessFromPidFile -Path $PipePidFile)) {
            Restart-PipelineRuntime -Reason "pipeline process exited"
        }

        if (-not (Get-ProcessFromPidFile -Path $PidFile)) {
            if ($Frames -gt 0) {
                Write-WatchLog "Frame-limited capture finished; watchdog exiting"
                break
            }
            Restart-CaptureRuntime -Reason "capture process exited"
            continue
        }

        $mpegFrame = Get-Item -LiteralPath $MpegFramePath -ErrorAction SilentlyContinue
        if ($mpegFrame -and $mpegFrame.Length -gt 512) {
            if (-not $script:LastGoodMpegUtc -or
                $mpegFrame.LastWriteTimeUtc -gt $script:LastGoodMpegUtc) {
                $script:LastGoodMpegUtc = $mpegFrame.LastWriteTimeUtc
            }
        }

        $now = [DateTime]::UtcNow
        if ($now -lt $script:StallChecksAfterUtc) {
            continue
        }

        if (-not $script:LastGoodMpegUtc) {
            Restart-CaptureRuntime -Reason "no valid MPEG frame after startup"
            continue
        }

        $stalledFor = ($now - $script:LastGoodMpegUtc).TotalSeconds
        if ($stalledFor -ge $StallSeconds) {
            Restart-CaptureRuntime -Reason ("MPEG frame stalled for {0:N1}s" -f $stalledFor)
        }
    }
} finally {
    if ($Frames -gt 0) {
        Stop-CaptureRuntime
        Stop-PipelineRuntime
        Remove-Item -LiteralPath $WatchPidFile -Force -ErrorAction SilentlyContinue
    }
}
