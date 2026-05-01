@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\Start-EyeToyCamera.ps1" %*
echo.
echo In OBS: Add Source ^> Video Capture Device ^> PS2 EyeToy Camera.
echo This is a real DirectShow camera device, not a Media Source.
echo To adjust image: camera-settings.bat -Brightness 0.12 -Restart
echo.
pause
