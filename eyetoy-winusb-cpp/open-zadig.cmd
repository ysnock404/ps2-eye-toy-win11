@echo off
setlocal

echo In Zadig:
echo   1. Options ^> List All Devices
echo   2. Select the EyeToy video interface: USB\VID_054C^&PID_0155^&MI_00
echo   3. Choose WinUSB
echo   4. Replace Driver
echo.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0..\scripts\Ensure-Zadig.ps1" -Open
