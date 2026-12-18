# Sony PS2 EyeToy Namtai WinUSB/libusb capture tool

This is a user-mode Windows 11 C++ project for the Sony PS2 EyeToy Namtai
camera video interface:

```text
USB\VID_054C&PID_0155&MI_00
```

It does not install or implement a kernel driver. Bind only the video
interface to WinUSB/libusbK/libusb-win32 with Zadig, then access it through
libusb-1.0.

## What it does

- Enumerates USB devices and highlights `054c:0155`.
- Dumps device, configuration, interface, alternate setting, endpoint, string,
  and class/vendor extra descriptors.
- Claims interface `0` and selects alternate setting `4` by default.
- Sends the public OV519/EyeToy init sequence from `EyeToy-et-MPEG`.
- Starts the OV519 stream path using the reset/FRAR sequence used by the Linux
  OV519 driver.
- Queues asynchronous isochronous reads from endpoint `0x81`.
- Logs every libusb control request and every queued/completed isochronous
  transfer.
- Detects OV519 `0xff 0xff 0xff 0x50` SOF and `0xff 0xff 0xff 0x51` EOF
  frame markers.
- Saves raw OV519 packet dumps and stripped payload dumps.
- Attempts OpenCV decode as JPEG, raw YUY2/YUV422, then raw UYYVYY/YUV411.
- Shows a live preview with `cv::imshow` if a frame is decodable.
- `obs_virtualcam_writer.exe` can feed raw NV12 frames into the installed OBS
  Virtual Camera DirectShow device.

If the payload is not directly OpenCV-decodable, it is still saved. Current
evidence points to PS2 IPU/MPEG-like frame payloads for the Namtai EyeToy path,
not a standard JPEG stream.

## Build

See the [Windows build prerequisites](../docs/INSTALL.md#before-you-start).
From the repository root, `install.bat -BuildOnly` prepares and checks the
native binaries and FFmpeg. From this directory, `build-portable.cmd` builds
just the native tools in `build\`. It reuses existing dependencies or
fetches verified OpenCV and libusb archives on first use.

```powershell
.\build-portable.cmd
.\list-devices.cmd
.\open-zadig.cmd
.\descriptors.cmd
.\run-eyetoy.cmd --frames 300 --out dumps --trace
```

Alternative developer build with vcpkg (use a separate build directory):

```powershell
vcpkg install --triplet x64-windows
cmake -S . -B out -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
cmake --build out --config Release
```

Manual dependency path:

- Install OpenCV with CMake package files visible to `find_package(OpenCV)`.
- Install libusb-1.0 and set `LIBUSB_ROOT` if CMake cannot find it.

## Zadig setup

1. Plug in the EyeToy.
2. Open Zadig.
3. Enable `Options > List All Devices`.
4. Select the video interface matching `VID_054C PID_0155 MI_00`.
5. Install WinUSB first. If isochronous submits return `LIBUSB_ERROR_NOT_SUPPORTED`
   on your libusb build, try libusbK for that same interface.
6. Do not replace the audio interface unless you intentionally want to take it
   away from Windows audio.

## Run

List devices only:

```powershell
.\build\Release\eyetoy_winusb.exe --list
```

Dump descriptors only:

```powershell
.\build\Release\eyetoy_winusb.exe --descriptors-only
```

Capture 300 frames:

```powershell
.\build\Release\eyetoy_winusb.exe --frames 300 --out dumps --trace
```

Run until `Esc`, `q`, or `Ctrl+C`:

```powershell
.\build\Release\eyetoy_winusb.exe --out dumps
```

Useful options:

```text
--led-off
--interface 0
--alt 4
--endpoint 0x81
--width 320
--height 240
--stream-fps 30
--no-preview
--no-padding-filter
--transfer-count 8
--packets-per-transfer 8
--quiet
--trace
--libusb-debug
```

The raw tool defaults to `8` transfers x `8` packets for quick debugging.
The OBS start path uses `32` transfers x `16` packets, which is the stable
setting for continuous MPEG/IPU decode plus FFmpeg streaming.

## Frame format notes

The video interface exposes isochronous endpoint `0x81`. Public scwvision notes
show these alternate settings:

```text
alt 0: max packet 0
alt 1: max packet 384
alt 2: max packet 512
alt 3: max packet 768
alt 4: max packet 896
```

The OV519 packet header is 16 bytes:

```text
byte 0..2  ff ff ff
byte 3     50 = start of frame, 51 = end of frame
byte 9     non-zero = initial/sync frame without image data
byte 11    snapshot button bit in EOF packets
byte 14    EOF payload length low byte, units of 8 bytes
byte 15    EOF payload length high byte, units of 8 bytes
```

The tool writes:

```text
dumps/raw/frame_000000.ov519      full OV519 packet data with markers
dumps/payload/frame_000000.ipu    payload after SOF/EOF removal and default
                                  16-byte all-0xff padding removal
```

OpenCV preview is best-effort. `EyeToy-et-MPEG` removes the first 16 bytes of
its captured files and decodes them with external IPU decoders, so this project
keeps raw payloads even when OpenCV cannot display them.

## Source basis

- `Dandumontp/EyeToy-et-MPEG`: OV519 register writes, I2C bridge sequence,
  isochronous endpoint use, SOF/EOF raw dump behavior.
- `asciifaceman/scwvision`: public enumeration notes for config/interface/alt
  settings and endpoint `0x81`.
- Linux `gspca/ov519.c`: OV519 register transfer shape, stream restart/stop
  registers, and the documented 16-byte OV519 packet header.
- `Thief1987/EyeToyPS2Tool`: inspected as requested; it is a small Go
  `DATA.WAD` unpacker, not a USB/video capture implementation, so no USB
  transfer code was reused from it.

Public references:

- https://github.com/Dandumontp/EyeToy-et-MPEG
- https://github.com/asciifaceman/scwvision
- https://github.com/Thief1987/EyeToyPS2Tool
- https://github.com/torvalds/linux/blob/master/drivers/media/usb/gspca/ov519.c
