@echo off
setlocal
rem Let Windows PowerShell load its own built-in modules when launched from pwsh.
set "PSModulePath="
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\Install-EyeToyCamera.ps1" %*
set "RESULT=%errorlevel%"
if "%~1"=="" pause
exit /b %RESULT%
