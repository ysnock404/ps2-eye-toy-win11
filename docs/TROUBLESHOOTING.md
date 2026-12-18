# Troubleshooting

## Build failed

Use a fresh checkout of the latest version and run `install.bat -BuildOnly`
from a terminal. Check the first error above any final "Build failed" line.

- **'C:\Program' is not recognized or Missing portable CMake** — older
  scripts relied on a private tools directory. Update the whole project,
  including `scripts\` and `eyetoy-winusb-cpp\build-portable.cmd`.
- **Missing compiler, CMake or Ninja** — follow the [build prerequisites](INSTALL.md#before-you-start).
  Installing CMake alone does not install the compiler or Windows SDK.
- **Download or SHA-256 error** — check access to the release URL printed
  by the installer. Retry from a trusted connection. Do not disable the hash
  check. For an incomplete manually created dependency directory, rename
  just the folder named in the error and retry.
- **Generator mismatch or an old CMake cache** — build from a new checkout.
  Keep the original folder if a camera is already registered from it.
- **Cannot run a native tool** — check that its matching OpenCV and libusb
  DLLs are beside it. Rebuild with `eyetoy-winusb-cpp\build-portable.cmd`.
  For a prebuilt package, install the x64 Visual C++ Redistributable.

## OBS Does Not Show The Camera

Run:

```bat
stop-camera.bat
start-camera.bat
```

Then in OBS select:

```text
Video Capture Device > PS2 EyeToy Camera
```

Do not select `OBS Virtual Camera`.

## Install Says The DLL Is In Use

Close OBS and any app that may have opened `PS2 EyeToy Camera`, then run:

```bat
install.bat
```

The installer can reuse an already patched generated DLL, but if it needs to
replace that DLL, Windows will block it while OBS has it loaded.

## Camera Freezes

The start script runs a watchdog and uses larger USB buffers:

```text
--transfer-count 32
--packets-per-transfer 16
```

Check:

```text
eyetoy-winusb-cpp\runtime\watchdog.log
```

If it restarts once, that is the watchdog recovering the stream. If it restarts
repeatedly every few seconds, unplug/replug the EyeToy and run:

```bat
stop-camera.bat
start-camera.bat
```

## Red LED Is Wrong

Expected behavior:

```text
start-camera.bat  -> red LED on while capture is active
stop-camera.bat   -> red LED off
```

If OBS still shows a frozen old frame after the LED turns off, deactivate and
reactivate the `PS2 EyeToy Camera` source in OBS.

If the LED stays on after `stop-camera.bat`, the process was probably killed
before Windows let the native cleanup run. Current builds send a second
`--led-off` USB command from the stop script; if an older build still leaves it
on, rebuild or unplug/replug the EyeToy once.

## Black Or White Preview

Make sure the camera is started before opening it in OBS:

```bat
start-camera.bat
```

If OBS already has the source open, deactivate/reactivate the source or restart
OBS.

## Wrong Driver Interface

Correct:

```text
USB\VID_054C&PID_0155&MI_00 -> WinUSB
```

Wrong for video:

```text
USB\VID_054C&PID_0155&MI_01
```

`MI_01` is the microphone.

## Too Dark

Run:

```bat
camera-settings.bat -Brightness 0.12 -Contrast 1.15 -Restart
```

Use small increments. Too much brightness washes out the old EyeToy sensor fast.
