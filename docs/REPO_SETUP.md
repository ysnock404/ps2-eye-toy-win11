# Repository Setup

Recommended files to commit:

```text
.gitattributes
.gitignore
README.md
install.bat
start-camera.bat
stop-camera.bat
camera-settings.bat
open-windows-camera-settings.bat
config/camera-settings.example.json
docs/
scripts/
eyetoy-winusb-cpp/CMakeLists.txt
eyetoy-winusb-cpp/include/
eyetoy-winusb-cpp/src/
eyetoy-winusb-cpp/third_party/
eyetoy-winusb-cpp/*.cmd
eyetoy-winusb-cpp/README.md
eyetoy-winusb-cpp/vcpkg.json
```

Do not commit:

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
*.log
*.png
*.zip
*.7z
```

Before making the repo public, choose and add a license. Do not publish without
checking the licenses of bundled third-party source and tools.
