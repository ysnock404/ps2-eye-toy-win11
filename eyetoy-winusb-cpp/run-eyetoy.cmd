@echo off
setlocal

set "PROJECT=%~dp0"
set "TOOLS=%PROJECT%..\tools\portable-build"
set "EXE=%PROJECT%build\eyetoy_winusb.exe"

if not exist "%EXE%" (
  call "%PROJECT%build-portable.cmd" || exit /b 1
)

set "PATH=%PROJECT%build;%TOOLS%\libusb\VS2022\MS64\dll;%TOOLS%\opencv\opencv\build\x64\vc16\bin;%PATH%"

if "%~1"=="" (
  "%EXE%" --out "%PROJECT%dumps"
) else (
  "%EXE%" %*
)
