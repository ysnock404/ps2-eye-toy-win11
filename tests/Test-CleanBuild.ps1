# Windows 11 x64 regression test for #1. Uses a fresh copy without tools or
# build outputs. Requires the source build prerequisites and network access.
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$TempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$Work = Join-Path $TempRoot ("EyeToy test " + [guid]::NewGuid().ToString('N'))
$Native = Join-Path $Work 'eyetoy-winusb-cpp'

function Test-Install([switch]$Cached) {
    $Lines = & "$Work\install.bat" -BuildOnly
    $Code = $LASTEXITCODE
    $Lines | ForEach-Object { Write-Host $_ }
    if ($Code -ne 0 -or -not ($Lines -match 'Build check OK')) {
        throw "Build check failed (exit $Code)."
    }
    if ($Cached -and ($Lines -match 'Downloading|Building native tools')) {
        throw 'Second run did not reuse the existing tools.'
    }
}

New-Item -ItemType Directory -Path $Work | Out-Null
try {
    New-Item -ItemType Directory -Path $Native | Out-Null
    Copy-Item -LiteralPath "$Root\install.bat", "$Root\scripts" -Destination $Work -Recurse
    foreach ($Item in 'include', 'src', 'third_party', 'CMakeLists.txt', 'build-portable.cmd') {
        Copy-Item -LiteralPath "$Root\eyetoy-winusb-cpp\$Item" -Destination $Native -Recurse
    }
    # Keep system tools, but do not depend on globally installed CMake/Ninja.
    $OldPath = $env:PATH
    try {
        $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
        Test-Install
        Test-Install -Cached
    } finally {
        $env:PATH = $OldPath
    }
    Write-Host 'Clean and cached builds passed in a path containing spaces.'
} finally {
    if ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($Work)) -eq $TempRoot) {
        Remove-Item -LiteralPath $Work -Recurse -Force
    }
}
