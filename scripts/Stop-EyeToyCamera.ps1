$ErrorActionPreference = "SilentlyContinue"

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Project = Join-Path $Root "eyetoy-winusb-cpp"
$StateDir = Join-Path $Project "runtime"
$PidFile = Join-Path $StateDir "camera.pid"
$PipePidFile = Join-Path $StateDir "virtualcam-pipeline.pid"
$WatchPidFile = Join-Path $StateDir "watchdog.pid"
$Exe = Join-Path $Project "build\eyetoy_winusb.exe"
$BuildDir = Join-Path $Project "build"
$Tools = Join-Path $Root "tools\portable-build"

$env:PATH = @(
    $BuildDir,
    (Join-Path $Tools "libusb\VS2022\MS64\dll"),
    (Join-Path $Tools "opencv\opencv\build\x64\vc16\bin"),
    $env:PATH
) -join ';'

foreach ($file in @($WatchPidFile, $PidFile, $PipePidFile)) {
    if (Test-Path $file) {
        $pidValue = [int](Get-Content -LiteralPath $file -Raw)
        $proc = Get-Process -Id $pidValue
        if ($proc) {
            Stop-Process -Id $pidValue -Force
            Write-Host "Stopped PID $pidValue"
        }
        Remove-Item -LiteralPath $file -Force
    }
}

$processes = Get-CimInstance Win32_Process |
    Where-Object {
        ($_.Name -ieq "eyetoy_winusb.exe" -and $_.CommandLine -like "*--mpegts*") -or
        ($_.Name -ieq "obs_virtualcam_writer.exe") -or
        ($_.Name -ieq "ffmpeg.exe" -and (
            $_.CommandLine -like "*udp://*5000*" -or
            $_.CommandLine -like "*udp://*5010*" -or
            $_.CommandLine -like "*localport=5011*")) -or
        ($_.Name -ieq "cmd.exe" -and $_.CommandLine -like "*obs_virtualcam_writer*") -or
        ($_.Name -ieq "powershell.exe" -and $_.CommandLine -like "*Watch-EyeToyCamera.ps1*")
    }

foreach ($p in $processes) {
    Stop-Process -Id $p.ProcessId -Force
    Write-Host "Stopped $($p.Name) PID $($p.ProcessId)"
}

if (Test-Path $Exe) {
    & $Exe --led-off --quiet
    if ($LASTEXITCODE -eq 0) {
        Write-Host "EyeToy red LED off command sent."
    } else {
        Write-Warning "Could not send EyeToy red LED off command. Unplug/replug the camera if the LED stays on."
    }
}

Write-Host "Camera stopped."
