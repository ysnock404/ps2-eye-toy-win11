# GitHub Release Checklist

## Main UX

Users should only need:

```bat
install.bat
start-camera.bat
camera-settings.bat
camera-settings-ui.bat
stop-camera.bat
uninstall.bat
```

OBS source type:

```text
Video Capture Device
```

OBS device:

```text
PS2 EyeToy Camera
```

Do not document the old Browser Source / HTML / latest.png / Media Source
approaches.

Image settings are handled by:

```bat
camera-settings.bat
camera-settings-ui.bat
```

The old Windows settings shortcut is kept as a compatibility alias for the
project settings panel:

```bat
open-windows-camera-settings.bat
```

Make clear that project image settings are FFmpeg filters, because the exposed
camera is virtual and Windows may not expose hardware ProcAmp controls.

## Correct Driver

Zadig target:

```text
USB\VID_054C&PID_0155&MI_00
Interface 0
OM0530 -> WinUSB
```

Do not change:

```text
USB\VID_054C&PID_0155&MI_01
Interface 1
USB Audio / microphone
```

Do not commit or bundle `zadig-2.9.exe` in the Git repo. `install.bat` downloads
it from the official `pbatard/libwdi` GitHub release only when `MI_00` is not
already bound to WinUSB, then verifies its SHA-256.

## Commit

Commit:

```text
.gitattributes
README.md
install.bat
uninstall.bat
start-camera.bat
stop-camera.bat
camera-settings.bat
camera-settings-ui.bat
open-windows-camera-settings.bat
config/camera-settings.example.json
scripts/
docs/
eyetoy-winusb-cpp/CMakeLists.txt
eyetoy-winusb-cpp/include/
eyetoy-winusb-cpp/src/
eyetoy-winusb-cpp/third_party/
eyetoy-winusb-cpp/*.cmd
```

Do not commit:

```text
eyetoy-winusb-cpp/build/
eyetoy-winusb-cpp/runtime/
eyetoy-winusb-cpp/dumps/
tools/portable-build/
tools/ffmpeg-*/
tools/procmon/
archive/
runtime/
config/camera-settings.json
*.log
*.ts
*.png
```

## Release ZIP

For a release ZIP meant for non-developers, include:

```text
tools/portable-build/
tools/ffmpeg-8.1-essentials_build/
```

These caches are optional for a source checkout. With the
[build prerequisites](INSTALL.md#before-you-start), the installer downloads
missing OpenCV, libusb and FFmpeg packages and verifies their SHA-256 hashes.
Zadig is downloaded separately only if needed.

## License

Pick a project license before publishing publicly. Also check bundled
third-party source/tool licenses before uploading a release ZIP.

## Smoke Test

With the C++ workload and its bundled CMake tools installed, run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tests\Test-CleanBuild.ps1
```

This runs `install.bat -BuildOnly` twice in a temporary folder with spaces
in its name. It checks a clean source build and reuse of the cached files
without requiring a camera or a global CMake/Ninja installation.

Run:

```bat
install.bat
start-camera.bat -Frames 120
stop-camera.bat
```

Expected:

- `install.bat` says `Install OK`.
- `start-camera.bat` prints `Video Capture Device > PS2 EyeToy Camera`.
- OBS can open `PS2 EyeToy Camera` as a Video Capture Device at `640x480 @ 30 fps`.
- `camera-settings.bat -Show` prints the current brightness/contrast/saturation/gamma values.
- `eyetoy-winusb-cpp\runtime\watchdog.log` should show the pipeline and capture
  starting. It should not restart repeatedly during a 60-90 second smoke test.
- The default start path should use `--transfer-count 32` and
  `--packets-per-transfer 16`; lower USB buffering can make the decoder lose
  sync after a short time.
