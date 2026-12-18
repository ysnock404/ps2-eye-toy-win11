# PS2 EyeToy Namtai Camera for Windows 11 + OBS

User-mode Windows 11 pipeline that turns the PS2 EyeToy Namtai into a real
DirectShow camera source named **PS2 EyeToy Camera**.

It does **not** use the old unsigned Logitech/Namtai webcam driver. The video
path is:

```text
EyeToy USB MI_00 -> WinUSB/libusb -> IPU/MPEG decode -> FFmpeg -> DirectShow camera
```

OBS, Discord, Chrome, Teams, etc. can then select **PS2 EyeToy Camera** as a
normal camera device.

Tested hardware:

```text
USB\VID_054C&PID_0155&MI_00
Sony EyeToy USB camera Namtai
```

## Quick Start

Use Windows 11 x64 with OBS Studio installed. For a Git clone or GitHub
**Download ZIP**, install Visual Studio 2022 or newer Build Tools with
**Desktop development with C++** (MSVC x64, Windows SDK and C++ CMake tools
for Windows). Extract the project to a writable folder.

The first build downloads about 310 MB of OpenCV, libusb and FFmpeg from
pinned releases and checks their SHA-256 hashes. The installer creates
`tools\` itself. You do not need to recreate the folder or install a
specific standalone CMake version.

To check the build without a camera, driver changes or elevation, run
`install.bat -BuildOnly` in a terminal. See [installation](docs/INSTALL.md)
and [build troubleshooting](docs/TROUBLESHOOTING.md#build-failed).

For normal use, plug in the EyeToy, then run:

```bat
install.bat
start-camera.bat
```

When the capture process is actually using the EyeToy, the physical red LED
should turn on. `stop-camera.bat` turns the stream off and switches the LED off.

In OBS:

```text
Add Source > Video Capture Device > PS2 EyeToy Camera
Resolution/FPS: 640x480 @ 30 fps
```

To adjust image settings:

```bat
camera-settings.bat
camera-settings-ui.bat
camera-settings.bat -Brightness 0.12 -Contrast 1.15 -Saturation 1.10
camera-settings.bat -Reset
```

Running `camera-settings.bat` without arguments opens a small settings panel
with sliders. While `start-camera.bat` is running, slider changes are applied by
restarting only the video filter pipeline, so OBS updates without typing
commands.

The command-line form still works for scripts. Restart manually only if the
camera was not running while the values were changed:

```bat
stop-camera.bat
start-camera.bat
```

To open the project settings panel from the old shortcut:

```bat
open-windows-camera-settings.bat
```

The reliable brightness/contrast path is `camera-settings.bat`, because the
DirectShow device is virtual and Windows may not expose normal hardware camera
controls for it.

## OBS Rules

After `start-camera.bat`, add the camera in OBS:

1. Add Source > Video Capture Device
2. Select `PS2 EyeToy Camera`
3. If OBS asks for a mode, use `640x480` and `30 fps`.

No Browser Source. No HTML file. No PNG screenshot loop. No OBS Media Source in
your scene.

## Driver Binding

`install.bat` checks/builds the native tool and verifies that the EyeToy video interface is bound to WinUSB.

If Zadig opens, select exactly:

<img width="723" height="314" alt="Screenshot 2026-05-01 184935" src="https://github.com/user-attachments/assets/b4b06f82-6f67-4bcd-83a5-f6730825cebd" />



```text
Interface 0 / MI_00 / OM0530 -> WinUSB
```

The repo does not include `zadig-2.9.exe`. If WinUSB is missing,
`install.bat` downloads Zadig from the official `pbatard/libwdi` GitHub release
and verifies its SHA-256 before opening it. If `MI_00` is already WinUSB, Zadig
is skipped.

Do **not** replace:

```text
Interface 1 / MI_01
```

`MI_01` is the microphone.

## Image Settings

`camera-settings.bat` writes local settings to:

```text
config\camera-settings.json
```

That file is intentionally ignored by git. The repo includes:

```text
config\camera-settings.example.json
```

Supported image settings:

```text
Brightness  -1.0 to 1.0   default 0.0
Contrast     0.1 to 3.0   default 1.0
Saturation   0.0 to 3.0   default 1.0
Gamma        0.1 to 3.0   default 1.0
Mirror       true/false   default false
```

Examples:

```bat
camera-settings.bat -Show
camera-settings.bat -Brightness 0.15
camera-settings.bat -Brightness 0.10 -Contrast 1.20 -Saturation 1.15 -Gamma 1.05
camera-settings.bat -Mirror
camera-settings.bat -NoMirror
camera-settings.bat -Reset
camera-settings.bat -Brightness 0.10 -Restart
```

## Scripts

```text
install.bat                       one-time setup and driver check
uninstall.bat                     unregisters PS2 EyeToy Camera from Windows
start-camera.bat                  starts the PS2 EyeToy Camera feed
stop-camera.bat                   stops the stream and FFmpeg
camera-settings.bat               opens the settings panel, or edits via args
camera-settings-ui.bat            opens the settings panel
open-windows-camera-settings.bat  compatibility shortcut for the settings panel
```

`start-camera.bat` runs a small watchdog. If the old EyeToy MPEG/IPU stream
loses sync, the capture process is restarted instead of leaving OBS stuck on an
old frame. The default USB buffering is `32` transfers x `16` packets because
the decoder and FFmpeg need more headroom than the raw test tool defaults.
The red LED is tied to this capture process, so it should be on while the
watchdog has the camera open and off after `stop-camera.bat`.

Advanced start options:

```bat
start-camera.bat -Fps 30 -OutputWidth 640 -OutputHeight 480
start-camera.bat -Fps 15 -OutputWidth 640 -OutputHeight 480
start-camera.bat -Width 640 -Height 480 -Fps 30
start-camera.bat -TransferCount 32 -PacketsPerTransfer 16
start-camera.bat -Brightness 0.10 -Contrast 1.15
start-camera.bat -Frames 300
```

Default OBS output is `640x480 @ 30 fps`. The stable capture mode is `320x240`
and FFmpeg scales that live stream to VGA for OBS. Real sensor `640x480` is
experimental because the Namtai VGA IPU payload currently fails the bundled
decoder.

## Project Layout

```text
eyetoy-winusb-cpp/
  include/eyetoy/       public headers
  src/                  capture, USB, IPU conversion, MPEG-TS streamer
  src/obs_virtualcam_writer.cpp
  third_party/          bundled IPU decoder source
  build-portable.cmd    native build helper

scripts/
  Build-EyeToy.ps1
  Ensure-EyeToyDependency.ps1
  Install-EyeToyCamera.ps1
  Uninstall-EyeToyCamera.ps1
  Uninstall-Ps2EyeToyVirtualCamera.ps1
  Start-EyeToyCamera.ps1
  Stop-EyeToyCamera.ps1
  Watch-EyeToyCamera.ps1
  Configure-EyeToyImage.ps1
  Show-EyeToyCameraSettings.ps1

config/
  camera-settings.example.json

tools/
  portable-build/       OpenCV, libusb, optional portable CMake/Ninja and Zadig
  ffmpeg-*/             FFmpeg
```

Runtime files are written under:

```text
eyetoy-winusb-cpp\runtime
```

That folder is ignored by Git.

## What To Commit

Commit source, scripts, docs, and config examples. Do not commit builds,
captures, logs, local image settings, legacy experiments, or portable dependency
downloads.

The `.gitignore` already excludes:

```text
archive/
runtime/
eyetoy-winusb-cpp/build/
eyetoy-winusb-cpp/runtime/
eyetoy-winusb-cpp/dumps/
tools/portable-build/
tools/ffmpeg-*/
tools/procmon/
config/camera-settings.json
```

For a user-friendly GitHub release, upload a ZIP that includes the portable
build/runtime dependencies, but do not include Zadig. `install.bat` downloads
Zadig only if the user still needs to bind `MI_00` to WinUSB.

Before publishing, choose a project license and add `LICENSE`. I did not add one
automatically because only the repo owner should choose the legal license.

## Known Limitations

- The physical EyeToy USB interface is still WinUSB, not UVC.
- The Windows/OBS camera device is `PS2 EyeToy Camera`, fed directly by this
  project.
- The start script uses a watchdog and larger USB buffers to avoid the freeze
  where the MPEG/IPU decoder loses sync and OBS keeps the last frame.
- Real sensor `640x480` is experimental; the stable capture mode is scaled to
  `640x480 @ 30 fps` for the virtual camera.
- Image controls are FFmpeg filters in this project, not hardware UVC controls.

## Docs

- [Install Guide](docs/INSTALL.md)
- [OBS Setup](docs/OBS.md)
- [Camera Settings](docs/CAMERA_SETTINGS.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md)
- [GitHub Release Checklist](docs/GITHUB_RELEASE.md)

## Credits

- https://github.com/Dandumontp/EyeToy-et-MPEG
- https://github.com/samehb/IPUDecoder
- https://github.com/asciifaceman/scwvision
- libusb, Zadig/libwdi, FFmpeg, OpenCV, CMake, Ninja
