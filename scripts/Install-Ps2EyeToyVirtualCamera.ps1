$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Project = Join-Path $Root "eyetoy-winusb-cpp"
$BuildDir = Join-Path $Project "build"
$CameraDir = Join-Path $BuildDir "ps2-eyetoy-virtualcam"

$ObsDshowDir = "C:\Program Files\obs-studio\data\obs-plugins\win-dshow"
$Source64 = Join-Path $ObsDshowDir "obs-virtualcam-module64.dll"
$Source32 = Join-Path $ObsDshowDir "obs-virtualcam-module32.dll"
$Target64 = Join-Path $CameraDir "ps2-eyetoy-virtualcam-module64.dll"
$Target32 = Join-Path $CameraDir "ps2-eyetoy-virtualcam-module32.dll"

$OldName = "OBS Virtual Camera"
$NewName = "PS2 EyeToy Camera"
$OldMapping = "OBSVirtualCamVideo"
$NewMapping = "PS2EyeToyCamVideo"
$OldGuid = [Guid]"A3FCE0F5-3493-419F-958A-ABA1250EC20B"
$NewGuid = [Guid]"59B0D49F-2A5E-4D7A-B252-36FA4A0D14E7"

function Test-Admin {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Replace-Bytes {
    param(
        [byte[]]$Bytes,
        [byte[]]$Old,
        [byte[]]$New,
        [switch]$PadWithZero,
        [int]$ExpectedMinimum = 1
    )

    if ($New.Length -gt $Old.Length) {
        throw "Replacement is longer than original binary pattern."
    }

    $count = 0
    for ($i = 0; $i -le $Bytes.Length - $Old.Length; $i++) {
        $match = $true
        for ($j = 0; $j -lt $Old.Length; $j++) {
            if ($Bytes[$i + $j] -ne $Old[$j]) {
                $match = $false
                break
            }
        }
        if ($match) {
            for ($j = 0; $j -lt $New.Length; $j++) {
                $Bytes[$i + $j] = $New[$j]
            }
            if ($PadWithZero) {
                for ($j = $New.Length; $j -lt $Old.Length; $j++) {
                    $Bytes[$i + $j] = 0
                }
            }
            $count++
            $i += $Old.Length - 1
        }
    }

    if ($count -lt $ExpectedMinimum) {
        throw "Pattern not found while patching virtual camera module."
    }
}

function Test-ContainsBytes {
    param(
        [byte[]]$Bytes,
        [byte[]]$Pattern
    )

    if ($Pattern.Length -eq 0 -or $Bytes.Length -lt $Pattern.Length) {
        return $false
    }

    for ($i = 0; $i -le $Bytes.Length - $Pattern.Length; $i++) {
        $match = $true
        for ($j = 0; $j -lt $Pattern.Length; $j++) {
            if ($Bytes[$i + $j] -ne $Pattern[$j]) {
                $match = $false
                break
            }
        }
        if ($match) {
            return $true
        }
    }

    return $false
}

function Test-PatchedVirtualCamDll {
    param([string]$Path)

    if (-not (Test-Path $Path)) {
        return $false
    }

    try {
        $bytes = [IO.File]::ReadAllBytes($Path)
    } catch {
        return $false
    }

    return (
        (Test-ContainsBytes -Bytes $bytes -Pattern ([Text.Encoding]::Unicode.GetBytes($NewName))) -and
        (Test-ContainsBytes -Bytes $bytes -Pattern ([Text.Encoding]::Unicode.GetBytes($NewMapping))) -and
        (Test-ContainsBytes -Bytes $bytes -Pattern ($NewGuid.ToByteArray()))
    )
}

function Patch-VirtualCamDll {
    param(
        [string]$Source,
        [string]$Target
    )

    if (-not (Test-Path $Source)) {
        throw "Missing OBS virtual camera module: $Source"
    }

    if (Test-PatchedVirtualCamDll -Path $Target) {
        Write-Host "Using existing patched DirectShow module: $Target"
        return
    }

    try {
        Copy-Item -LiteralPath $Source -Destination $Target -Force -ErrorAction Stop
    } catch {
        throw "Could not update generated DirectShow DLL: $Target. Close OBS and any app using PS2 EyeToy Camera, then run install.bat again. Original error: $($_.Exception.Message)"
    }

    $bytes = [IO.File]::ReadAllBytes($Target)

    Replace-Bytes `
        -Bytes $bytes `
        -Old ([Text.Encoding]::Unicode.GetBytes($OldName)) `
        -New ([Text.Encoding]::Unicode.GetBytes($NewName)) `
        -PadWithZero `
        -ExpectedMinimum 1

    Replace-Bytes `
        -Bytes $bytes `
        -Old ([Text.Encoding]::Unicode.GetBytes($OldMapping)) `
        -New ([Text.Encoding]::Unicode.GetBytes($NewMapping)) `
        -PadWithZero `
        -ExpectedMinimum 1

    Replace-Bytes `
        -Bytes $bytes `
        -Old ($OldGuid.ToByteArray()) `
        -New ($NewGuid.ToByteArray()) `
        -ExpectedMinimum 1

    try {
        [IO.File]::WriteAllBytes($Target, $bytes)
    } catch {
        throw "Could not write patched DirectShow DLL: $Target. Close OBS and any app using PS2 EyeToy Camera, then run install.bat again. Original error: $($_.Exception.Message)"
    }
}

if (-not (Test-Admin)) {
    throw "Administrator rights are required to register PS2 EyeToy Camera."
}

New-Item -ItemType Directory -Force -Path $CameraDir | Out-Null

Patch-VirtualCamDll -Source $Source64 -Target $Target64
Patch-VirtualCamDll -Source $Source32 -Target $Target32

& "$env:windir\System32\regsvr32.exe" /i /s $Target64
if ($LASTEXITCODE -ne 0) {
    throw "64-bit PS2 EyeToy Camera registration failed."
}

& "$env:windir\SysWOW64\regsvr32.exe" /i /s $Target32
if ($LASTEXITCODE -ne 0) {
    throw "32-bit PS2 EyeToy Camera registration failed."
}

$clsidPath = "HKLM:\SOFTWARE\Classes\CLSID\{$($NewGuid.Guid.ToUpperInvariant())}"
if (-not (Test-Path $clsidPath)) {
    throw "PS2 EyeToy Camera registry check failed after registration."
}

Write-Host "PS2 EyeToy Camera registered."
