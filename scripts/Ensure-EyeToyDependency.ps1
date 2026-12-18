param(
    [Parameter(Mandatory)]
    [ValidateSet('OpenCV', 'libusb', 'FFmpeg')]
    [string]$Name
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Tools = Join-Path $Root 'tools\portable-build'

# SHA-256 digests of the exact upstream release assets. Extract data only:
# even the OpenCV self-extracting archive is never run as an executable.
switch ($Name) {
    'OpenCV' {
        $Url = 'https://github.com/opencv/opencv/releases/download/4.13.0/opencv-4.13.0-windows.exe'
        $Hash = 'f0e98c302464d6860777a7015065e11b9b271b5394e6ba92663f0cf1fc303f2c'
        $Destination = Join-Path $Tools 'opencv'
        $Members = @('opencv/build/include', 'opencv/build/*.cmake',
                     'opencv/build/x64/vc16/lib', 'opencv/build/x64/vc16/bin/*.dll')
        $Required = @('opencv\build\OpenCVConfig.cmake', 'opencv\build\include\opencv2\core.hpp',
                      'opencv\build\x64\vc16\lib\opencv_world*.lib', 'opencv\build\x64\vc16\bin\opencv_world*.dll')
    }
    'libusb' {
        $Url = 'https://github.com/libusb/libusb/releases/download/v1.0.29/libusb-1.0.29.7z'
        $Hash = '964a38152ca9a104cd00ec8d2f0617b89cd814f9b635e29763c68563d951521d'
        $Destination = Join-Path $Tools 'libusb'
        $Members = @('include/libusb.h', 'VS2022/MS64/dll/libusb-1.0.lib', 'VS2022/MS64/dll/libusb-1.0.dll')
        $Required = $Members
    }
    'FFmpeg' {
        $Url = 'https://github.com/GyanD/codexffmpeg/releases/download/8.1/ffmpeg-8.1-essentials_build.zip'
        $Hash = '8748283d821613d930b0e7be685aaa9df4ca6f0ad4d0c42fd02622b3623463c6'
        $Destination = Join-Path $Root 'tools\ffmpeg-8.1-essentials_build'
        $Members = @('ffmpeg-8.1-essentials_build/bin/ffmpeg.exe')
        $Required = @('bin\ffmpeg.exe')
    }
}

function Test-DependencyFiles([string]$Folder) {
    foreach ($File in $Required) {
        $Pattern = Join-Path ([WildcardPattern]::Escape($Folder)) $File
        if (-not (Test-Path -Path $Pattern -PathType Leaf)) { return $false }
    }
    return $true
}

if (Test-DependencyFiles $Destination) { return }
if (Test-Path -LiteralPath $Destination) {
    throw "Incomplete $Name folder: $Destination. Rename it and retry to download a fresh copy."
}

$TempDir = Join-Path $Tools ([guid]::NewGuid().ToString('N'))
$Archive = Join-Path $TempDir 'download'
$Extract = Join-Path $TempDir 'files'
New-Item -ItemType Directory -Path $Extract -Force | Out-Null
try {
    Write-Host "Downloading $Name from $Url"
    & "$env:SystemRoot\System32\curl.exe" -q --fail --location --proto '=https' --retry 2 --silent --show-error --output $Archive $Url
    if ($LASTEXITCODE -ne 0) { throw "Could not download $Name. Check the connection and retry." }
    if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne $Hash) {
        throw "$Name SHA-256 verification failed. Refusing to extract."
    }

    Write-Host "Extracting $Name..."
    & "$env:SystemRoot\System32\tar.exe" -xf $Archive -C $Extract @Members
    if ($LASTEXITCODE -ne 0) { throw "Could not extract $Name using Windows tar.exe." }
    $Payload = if ($Name -eq 'FFmpeg') { Join-Path $Extract 'ffmpeg-8.1-essentials_build' } else { $Extract }
    if (-not (Test-DependencyFiles $Payload)) { throw "Required files missing from $Name archive." }
    [IO.Directory]::Move($Payload, $Destination)
} finally {
    # This GUID directory was created above, under the ignored portable cache.
    if ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($TempDir)) -eq $Tools) {
        Remove-Item -LiteralPath $TempDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}
