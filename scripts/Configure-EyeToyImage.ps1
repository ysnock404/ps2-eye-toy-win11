param(
    [double]$Brightness = 0.0,
    [double]$Contrast = 1.0,
    [double]$Saturation = 1.0,
    [double]$Gamma = 1.0,
    [switch]$Mirror,
    [switch]$NoMirror,
    [switch]$Reset,
    [switch]$Show,
    [switch]$Restart,
    [switch]$OpenWindowsSettings
)

$ErrorActionPreference = "Stop"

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

function Limit-Double {
    param(
        [string]$Name,
        [double]$Value,
        [double]$Min,
        [double]$Max
    )
    if ($Value -lt $Min -or $Value -gt $Max) {
        throw "$Name must be between $Min and $Max."
    }
    return $Value
}

function Ask-Double {
    param(
        [string]$Label,
        [double]$Current,
        [double]$Min,
        [double]$Max
    )
    $answer = Read-Host "$Label [$Current] ($Min to $Max, blank keeps current)"
    if ([string]::IsNullOrWhiteSpace($answer)) {
        return $Current
    }
    return Limit-Double -Name $Label -Value ([double]$answer) -Min $Min -Max $Max
}

function Show-Settings {
    param([System.Collections.IDictionary]$Settings)
    Write-Host ""
    Write-Host "Current EyeToy image settings:"
    Write-Host "  Brightness: $($Settings.brightness)    range -1.0 to 1.0, default 0.0"
    Write-Host "  Contrast:   $($Settings.contrast)      range 0.1 to 3.0, default 1.0"
    Write-Host "  Saturation: $($Settings.saturation)    range 0.0 to 3.0, default 1.0"
    Write-Host "  Gamma:      $($Settings.gamma)         range 0.1 to 3.0, default 1.0"
    Write-Host "  Mirror:     $($Settings.mirror)        default false"
    Write-Host ""
}

if ($OpenWindowsSettings) {
    Start-Process "ms-settings:cameras"
}

$settings = Read-Settings

if ($Reset) {
    $settings = New-DefaultSettings
} else {
    if ($PSBoundParameters.ContainsKey("Brightness")) {
        $settings.brightness = Limit-Double -Name "Brightness" -Value $Brightness -Min -1.0 -Max 1.0
    }
    if ($PSBoundParameters.ContainsKey("Contrast")) {
        $settings.contrast = Limit-Double -Name "Contrast" -Value $Contrast -Min 0.1 -Max 3.0
    }
    if ($PSBoundParameters.ContainsKey("Saturation")) {
        $settings.saturation = Limit-Double -Name "Saturation" -Value $Saturation -Min 0.0 -Max 3.0
    }
    if ($PSBoundParameters.ContainsKey("Gamma")) {
        $settings.gamma = Limit-Double -Name "Gamma" -Value $Gamma -Min 0.1 -Max 3.0
    }
    if ($Mirror) {
        $settings.mirror = $true
    }
    if ($NoMirror) {
        $settings.mirror = $false
    }
}

$changedByArgs = $Reset -or $Mirror -or $NoMirror -or
    $PSBoundParameters.ContainsKey("Brightness") -or
    $PSBoundParameters.ContainsKey("Contrast") -or
    $PSBoundParameters.ContainsKey("Saturation") -or
    $PSBoundParameters.ContainsKey("Gamma")

if (-not $Show -and -not $changedByArgs -and -not $OpenWindowsSettings) {
    Show-Settings -Settings $settings
    $settings.brightness = Ask-Double -Label "Brightness" -Current ([double]$settings.brightness) -Min -1.0 -Max 1.0
    $settings.contrast = Ask-Double -Label "Contrast" -Current ([double]$settings.contrast) -Min 0.1 -Max 3.0
    $settings.saturation = Ask-Double -Label "Saturation" -Current ([double]$settings.saturation) -Min 0.0 -Max 3.0
    $settings.gamma = Ask-Double -Label "Gamma" -Current ([double]$settings.gamma) -Min 0.1 -Max 3.0
    $mirrorAnswer = Read-Host "Mirror image [$($settings.mirror)] (y/n, blank keeps current)"
    if ($mirrorAnswer -match '^(y|yes|s|sim)$') {
        $settings.mirror = $true
    } elseif ($mirrorAnswer -match '^(n|no|nao|não)$') {
        $settings.mirror = $false
    }
    $changedByArgs = $true
}

if ($changedByArgs) {
    Save-Settings -Settings $settings
    Write-Host "Saved image settings to:"
    Write-Host "  $ConfigPath"
}

Show-Settings -Settings $settings

if ($changedByArgs) {
    Write-Host "Restart the camera for the new settings to apply:"
    Write-Host "  stop-camera.bat"
    Write-Host "  start-camera.bat"
}

if ($Restart) {
    Write-Host ""
    Write-Host "Restarting EyeToy camera..."
    & $StopScript
    & $StartScript
}
