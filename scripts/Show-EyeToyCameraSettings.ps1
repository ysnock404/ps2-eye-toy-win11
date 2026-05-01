param(
    [switch]$SmokeTest
)

$ErrorActionPreference = "Stop"

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$ConfigDir = Join-Path $Root "config"
$ConfigPath = Join-Path $ConfigDir "camera-settings.json"
$StopScript = Join-Path $Root "scripts\Stop-EyeToyCamera.ps1"
$StartScript = Join-Path $Root "scripts\Start-EyeToyCamera.ps1"

function New-DefaultSettings {
    [ordered]@{
        brightness = 0.0
        contrast = 1.0
        saturation = 1.0
        gamma = 1.0
        mirror = $false
    }
}

function Read-Settings {
    $settings = New-DefaultSettings
    if (Test-Path $ConfigPath) {
        $json = Get-Content -Raw -LiteralPath $ConfigPath | ConvertFrom-Json
        foreach ($name in @("brightness", "contrast", "saturation", "gamma", "mirror")) {
            if ($json.PSObject.Properties.Name -contains $name) {
                $settings[$name] = $json.$name
            }
        }
    }
    return $settings
}

function Save-Settings {
    param([System.Collections.IDictionary]$Settings)
    New-Item -ItemType Directory -Force -Path $ConfigDir | Out-Null
    $Settings | ConvertTo-Json | Set-Content -LiteralPath $ConfigPath -Encoding ASCII
}

function To-TrackValue {
    param([double]$Value, [int]$Scale)
    return [int][Math]::Round($Value * $Scale)
}

function From-TrackValue {
    param([int]$Value, [int]$Scale)
    return [Math]::Round(($Value / $Scale), 2)
}

function Start-CameraRestart {
    $args = "-NoProfile -ExecutionPolicy Bypass -Command `"& '$StopScript'; & '$StartScript'`""
    Start-Process -FilePath "powershell.exe" -ArgumentList $args -WindowStyle Hidden
}

$settings = Read-Settings

$form = New-Object Windows.Forms.Form
$form.Text = "PS2 EyeToy Camera Settings"
$form.StartPosition = "CenterScreen"
$form.Size = New-Object Drawing.Size(560, 420)
$form.MinimumSize = New-Object Drawing.Size(520, 390)
$form.Font = New-Object Drawing.Font("Segoe UI", 9)

$status = New-Object Windows.Forms.Label
$status.AutoSize = $false
$status.Location = New-Object Drawing.Point(20, 318)
$status.Size = New-Object Drawing.Size(500, 28)
$status.Text = "Ready"

$liveApply = New-Object Windows.Forms.CheckBox
$liveApply.Location = New-Object Drawing.Point(20, 282)
$liveApply.Size = New-Object Drawing.Size(240, 24)
$liveApply.Text = "Apply live"
$liveApply.Checked = $true

$mirror = New-Object Windows.Forms.CheckBox
$mirror.Location = New-Object Drawing.Point(290, 282)
$mirror.Size = New-Object Drawing.Size(220, 24)
$mirror.Text = "Mirror image"
$mirror.Checked = [bool]$settings.mirror

$controls = @{}

function Add-Slider {
    param(
        [string]$Key,
        [string]$Label,
        [int]$Top,
        [int]$Min,
        [int]$Max,
        [int]$Scale,
        [double]$Value
    )

    $nameLabel = New-Object Windows.Forms.Label
    $nameLabel.Location = New-Object Drawing.Point(20, $Top)
    $nameLabel.Size = New-Object Drawing.Size(110, 24)
    $nameLabel.Text = $Label
    $form.Controls.Add($nameLabel)

    $track = New-Object Windows.Forms.TrackBar
    $track.Location = New-Object Drawing.Point(130, ($Top - 8))
    $track.Size = New-Object Drawing.Size(300, 45)
    $track.Minimum = $Min
    $track.Maximum = $Max
    $track.TickFrequency = [Math]::Max(1, [int](($Max - $Min) / 10))
    $track.Value = [Math]::Min($Max, [Math]::Max($Min, (To-TrackValue -Value $Value -Scale $Scale)))
    $form.Controls.Add($track)

    $valueLabel = New-Object Windows.Forms.Label
    $valueLabel.Location = New-Object Drawing.Point(445, $Top)
    $valueLabel.Size = New-Object Drawing.Size(70, 24)
    $valueLabel.Text = (From-TrackValue -Value $track.Value -Scale $Scale).ToString("0.00")
    $form.Controls.Add($valueLabel)

    $controls[$Key] = [pscustomobject]@{
        Track = $track
        ValueLabel = $valueLabel
        Scale = $Scale
    }
}

Add-Slider -Key "brightness" -Label "Brightness" -Top 25 -Min -100 -Max 100 -Scale 100 -Value ([double]$settings.brightness)
Add-Slider -Key "contrast" -Label "Contrast" -Top 85 -Min 10 -Max 300 -Scale 100 -Value ([double]$settings.contrast)
Add-Slider -Key "saturation" -Label "Saturation" -Top 145 -Min 0 -Max 300 -Scale 100 -Value ([double]$settings.saturation)
Add-Slider -Key "gamma" -Label "Gamma" -Top 205 -Min 10 -Max 300 -Scale 100 -Value ([double]$settings.gamma)

$timer = New-Object Windows.Forms.Timer
$timer.Interval = 500

function Get-CurrentSettings {
    $current = New-DefaultSettings
    foreach ($key in $controls.Keys) {
        $entry = $controls[$key]
        $current[$key] = From-TrackValue -Value $entry.Track.Value -Scale $entry.Scale
    }
    $current.mirror = [bool]$mirror.Checked
    return $current
}

function Update-ValueLabels {
    foreach ($key in $controls.Keys) {
        $entry = $controls[$key]
        $entry.ValueLabel.Text = (From-TrackValue -Value $entry.Track.Value -Scale $entry.Scale).ToString("0.00")
    }
}

function Queue-LiveSave {
    Update-ValueLabels
    if ($liveApply.Checked) {
        $timer.Stop()
        $timer.Start()
        $status.Text = "Updating..."
    } else {
        $status.Text = "Changed, not applied yet"
    }
}

function Save-CurrentSettings {
    Save-Settings -Settings (Get-CurrentSettings)
    $status.Text = "Saved. Running camera updates automatically."
}

$timer.Add_Tick({
    $timer.Stop()
    Save-CurrentSettings
})

foreach ($key in $controls.Keys) {
    $controls[$key].Track.Add_ValueChanged({ Queue-LiveSave })
}
$mirror.Add_CheckedChanged({ Queue-LiveSave })

$apply = New-Object Windows.Forms.Button
$apply.Location = New-Object Drawing.Point(20, 350)
$apply.Size = New-Object Drawing.Size(110, 30)
$apply.Text = "Apply"
$apply.Add_Click({ Save-CurrentSettings })

$reset = New-Object Windows.Forms.Button
$reset.Location = New-Object Drawing.Point(145, 350)
$reset.Size = New-Object Drawing.Size(110, 30)
$reset.Text = "Reset"
$reset.Add_Click({
    $controls["brightness"].Track.Value = 0
    $controls["contrast"].Track.Value = 100
    $controls["saturation"].Track.Value = 100
    $controls["gamma"].Track.Value = 100
    $mirror.Checked = $false
    Save-CurrentSettings
})

$restart = New-Object Windows.Forms.Button
$restart.Location = New-Object Drawing.Point(270, 350)
$restart.Size = New-Object Drawing.Size(120, 30)
$restart.Text = "Restart Camera"
$restart.Add_Click({
    Save-CurrentSettings
    $status.Text = "Restarting camera..."
    Start-CameraRestart
})

$windows = New-Object Windows.Forms.Button
$windows.Location = New-Object Drawing.Point(405, 350)
$windows.Size = New-Object Drawing.Size(115, 30)
$windows.Text = "Windows"
$windows.Add_Click({ Start-Process "ms-settings:cameras" })

$form.Controls.Add($liveApply)
$form.Controls.Add($mirror)
$form.Controls.Add($status)
$form.Controls.Add($apply)
$form.Controls.Add($reset)
$form.Controls.Add($restart)
$form.Controls.Add($windows)

if ($SmokeTest) {
    Update-ValueLabels
    Write-Host "Settings UI smoke test OK"
    return
}

[void]$form.ShowDialog()
