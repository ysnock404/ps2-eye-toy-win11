# Camera Settings

The PS2 EyeToy path here is not a normal UVC hardware webcam. Windows may not
show brightness/contrast controls for the virtual DirectShow camera.

Use this project command instead:

```bat
camera-settings.bat
camera-settings-ui.bat
```

With no arguments, `camera-settings.bat` opens a small settings panel with
sliders for brightness, contrast, saturation, gamma, and mirror. If
`start-camera.bat` is running, changes are picked up by the watchdog and applied
to the live video filter pipeline.

Useful examples:

```bat
camera-settings.bat -Show
camera-settings.bat -Brightness 0.12
camera-settings.bat -Brightness 0.10 -Contrast 1.15 -Saturation 1.10
camera-settings.bat -Gamma 1.10
camera-settings.bat -Mirror
camera-settings.bat -NoMirror
camera-settings.bat -Reset
camera-settings.bat -Brightness 0.10 -Restart
```

Ranges:

```text
Brightness  -1.0 to 1.0   default 0.0
Contrast     0.1 to 3.0   default 1.0
Saturation   0.0 to 3.0   default 1.0
Gamma        0.1 to 3.0   default 1.0
Mirror       true/false   default false
```

Settings are saved to:

```text
config\camera-settings.json
```

That local file is ignored by git. The repo includes:

```text
config\camera-settings.example.json
```

If the camera was not running while you changed settings, restart it:

```bat
stop-camera.bat
start-camera.bat
```

The old Windows settings shortcut now opens the project settings panel, because
Windows does not expose useful hardware ProcAmp controls for this virtual camera:

```bat
open-windows-camera-settings.bat
```
