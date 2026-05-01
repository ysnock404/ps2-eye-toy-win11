# Install Guide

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
