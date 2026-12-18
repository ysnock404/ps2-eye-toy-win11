$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $Root 'eyetoy-winusb-cpp'
$Build = Join-Path $Project 'build'
$Tools = Join-Path $Root 'tools\portable-build'
$Libusb = Join-Path $Tools 'libusb'
$OpenCV = Join-Path $Tools 'opencv\opencv\build'

# Call vswhere directly. A quoted FOR /F command is reparsed by cmd.exe
# and can truncate "C:\Program Files (x86)" at the first space.
$VsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$Advice = 'Install Visual Studio 2022 or newer Build Tools with Desktop development with C++, MSVC x64, Windows SDK and C++ CMake tools for Windows. See docs\INSTALL.md.'
if (-not (Test-Path -LiteralPath $VsWhere)) { throw $Advice }
$VS = & $VsWhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $VS) { throw $Advice }
$env:EYETOY_VCVARS = Join-Path $VS 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path -LiteralPath $env:EYETOY_VCVARS)) { throw $Advice }

# Import the developer command prompt environment into this build process only.
$Variables = & $env:ComSpec /d /c 'call "%EYETOY_VCVARS%" >nul && set'
if ($LASTEXITCODE -ne 0) { throw "Could not initialize the MSVC x64 environment. $Advice" }
foreach ($Line in $Variables) {
    if ($Line -match '^([^=]+)=(.*)$') {
        [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
    }
}

function Find-BuildTool([string]$Exe, [string]$Portable, [string]$Bundled) {
    $Folder = Join-Path $VS 'Common7\IDE\CommonExtensions\Microsoft\CMake'
    foreach ($Candidate in @((Join-Path $Tools $Portable), (Join-Path $Folder $Bundled))) {
        if (Test-Path -LiteralPath $Candidate -PathType Leaf) { return $Candidate }
    }
    $App = Get-Command $Exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($App) { return $App.Source }
    throw "Missing $Exe. Add it to PATH or install C++ CMake tools for Windows in Visual Studio Installer."
}

$CMake = Find-BuildTool 'cmake.exe' 'cmake\cmake-4.3.2-windows-x86_64\bin\cmake.exe' 'CMake\bin\cmake.exe'
$Ninja = Find-BuildTool 'ninja.exe' 'ninja\ninja.exe' 'Ninja\ninja.exe'
Write-Host "CMake: $CMake"
Write-Host "Ninja: $Ninja"
& "$PSScriptRoot\Ensure-EyeToyDependency.ps1" -Name libusb
& "$PSScriptRoot\Ensure-EyeToyDependency.ps1" -Name OpenCV

& $CMake -S $Project -B $Build -G Ninja "-DCMAKE_MAKE_PROGRAM:FILEPATH=$Ninja" "-DOpenCV_DIR:PATH=$OpenCV" "-DLIBUSB_ROOT:PATH=$Libusb" -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed. See the first error above and docs\TROUBLESHOOTING.md.' }
& $CMake --build $Build --config Release
if ($LASTEXITCODE -ne 0) { throw 'Native compilation failed. See the compiler output above.' }

Copy-Item -LiteralPath "$Libusb\VS2022\MS64\dll\libusb-1.0.dll" -Destination $Build -Force
Get-ChildItem -LiteralPath "$OpenCV\x64\vc16\bin" -Filter '*.dll' |
    Where-Object { $_.Name -notlike '*d.dll' } |
    Copy-Item -Destination $Build -Force
Write-Host "Built EyeToy tools in $Build"
