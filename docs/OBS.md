# OBS Setup

Use OBS like this:

```text
Add Source > Video Capture Device > PS2 EyeToy Camera
```

Recommended mode:

```text
Resolution: 640x480
FPS: 30
Video format: Any / NV12
```

The physical red LED should be on while `start-camera.bat` has the EyeToy open.
If OBS is showing the camera but the LED is off, restart with `stop-camera.bat`
then `start-camera.bat`.

Do not use:

```text
Media Source
Browser Source
Local File
HTML preview
PNG/latest.png loop
OBS Virtual Camera
```

`PS2 EyeToy Camera` is separate from `OBS Virtual Camera`, so OBS can still use
its own virtual camera output button normally.
