@echo off
setlocal
rem Do not inherit incompatible PowerShell 7 modules.
set "PSModulePath="
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0..\scripts\Build-EyeToy.ps1"
exit /b %errorlevel%
