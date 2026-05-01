@echo off
setlocal

for %%I in ("%~dp0.") do set "PROJECT=%%~fI"
for %%I in ("%PROJECT%\..") do set "WORKSPACE=%%~fI"
set "TOOLS=%WORKSPACE%\tools\portable-build"
set "CMAKE=%TOOLS%\cmake\cmake-4.3.2-windows-x86_64\bin\cmake.exe"
set "NINJA=%TOOLS%\ninja\ninja.exe"
set "OPENCV_DIR=%TOOLS%\opencv\opencv\build"
set "LIBUSB_ROOT=%TOOLS%\libusb"

for /f "usebackq tokens=*" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT set "VSROOT=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools"

if not exist "%CMAKE%" (
  echo Missing portable CMake: %CMAKE%
  exit /b 1
)

if not exist "%NINJA%" (
  echo Missing portable Ninja: %NINJA%
  exit /b 1
)

call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1

"%CMAKE%" -S "%PROJECT%" -B "%PROJECT%\build" -G Ninja -DCMAKE_MAKE_PROGRAM="%NINJA%" -DOpenCV_DIR="%OPENCV_DIR%" -DLIBUSB_ROOT="%LIBUSB_ROOT%" -DCMAKE_BUILD_TYPE=Release || exit /b 1

"%CMAKE%" --build "%PROJECT%\build" --config Release || exit /b 1

copy /Y "%LIBUSB_ROOT%\VS2022\MS64\dll\libusb-1.0.dll" "%PROJECT%\build\" >nul
copy /Y "%TOOLS%\opencv\opencv\build\x64\vc16\bin\*.dll" "%PROJECT%\build\" >nul

echo.
echo Built: %PROJECT%\build\eyetoy_winusb.exe
echo Built: %PROJECT%\build\obs_virtualcam_writer.exe
