# Install Guide

## Before you start

Use Windows 11 x64. Extract the entire ZIP into a writable folder, or
clone the repository. Keep the folder in place after installation.

- For the camera, install OBS Studio in its default location under
  `C:\Program Files\obs-studio`. Close OBS before registering the device.
- For a source checkout, use [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022)
  (2022 or newer). Select **Desktop development with C++** with the MSVC
  x64 tools, a Windows SDK and **C++ CMake tools for Windows**. The build
  looks for CMake and Ninja in the old portable layout, Visual Studio, then
  PATH. Standalone CMake must be at least 3.21.
- The first build needs Internet access to GitHub release assets. It uses
  Windows curl and tar to download, verify and extract libusb 1.0.29,
  OpenCV 4.13.0 and FFmpeg 8.1. Complete local copies are reused.

To verify a fresh checkout from PowerShell without a camera or admin rights:

```powershell
.\install.bat -BuildOnly
```

Look for `Build check OK`. This checks that both native programs and FFmpeg
start. It stops before touching a running stream, registering a camera or
changing USB drivers. Run the normal installer below when ready.

## 1. Plug In The EyeToy

Use the Sony/Namtai PS2 EyeToy:

```text
USB\VID_054C&PID_0155
EyeToy USB camera Namtai
```

## 2. Install

Run:

```bat
install.bat
```

If Zadig opens, select:

```text
Interface 0 / MI_00 / OM0530 -> WinUSB
```

Zadig is not stored in the repo. If WinUSB is missing, `install.bat` downloads
Zadig from the official `pbatard/libwdi` GitHub release, verifies the SHA-256,
then opens it. If the interface is already WinUSB, this step is skipped.

Do not replace:

```text
Interface 1 / MI_01
```

`MI_01` is the microphone/audio interface.

## 3. Start

Run:

```bat
start-camera.bat
```

The physical red LED should turn on while the capture process is using the
EyeToy.

The camera device exposed to Windows is:

```text
PS2 EyeToy Camera
```

## 4. Stop

Run:

```bat
stop-camera.bat
```

The red LED should turn off after the stream stops.

## 5. Image Settings

Run:

```bat
camera-settings.bat
```

This opens the project settings panel. While the camera is running, brightness,
contrast, saturation, gamma, and mirror changes are applied to the live video
pipeline.

## 6. Uninstall

Run:

```bat
uninstall.bat
```

This stops the camera pipeline, unregisters `PS2 EyeToy Camera` from Windows,
and removes the generated patched virtual camera DLL folder. It does not undo
the WinUSB binding on the physical EyeToy `MI_00` interface.

## Notes

- The physical USB device uses WinUSB/libusb, not UVC.
- The Windows camera exposed to apps is a DirectShow virtual camera.
- Default output is `640x480 @ 30 fps`.
- Stable capture mode is `320x240`, scaled to `640x480` for apps.
