# Building

Building from source is for the C++ libraries, or for Python on a platform
without a wheel; see [Python](Python.md) for the package.

## Dependencies

Required:
- [Freetype](https://freetype.org/)
- [LunaSVG](https://github.com/sammycage/lunasvg)
- [nlohmann JSON](https://github.com/nlohmann/json)
- [PNG](http://www.libpng.org/pub/png/libpng.html)
- [SDL2](https://libsdl.org/) or [SDL3](https://libsdl.org/)
- [ZLIB](https://zlib.net/)

Optional:
- [Native File Dialog Extended](https://github.com/btzy/nativefiledialog-extended) — for native file dialogs
- [nanobind](https://github.com/wjakob/nanobind) — for Python bindings

A CMake superbuild script builds all dependencies from source automatically.

## Linux

Requirements:
* Git
* CMake 3.31
* pkg-config, which SDL finds Wayland, PipeWire and PulseAudio with

Install system packages (Debian/Ubuntu):
```sh
sudo apt-get install build-essential git cmake pkg-config xorg-dev libglu1-mesa-dev mesa-common-dev mesa-utils libwayland-dev wayland-protocols libxkbcommon-dev libegl1-mesa-dev libdecor-0-dev
```

Install system packages (Rocky 8 and 9):
```sh
sudo dnf install git pkgconf-pkg-config libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel mesa-libGL-devel wayland-devel wayland-protocols-devel libxkbcommon-devel mesa-libEGL-devel
```
Rocky 9 also has libdecor-devel, for window decorations on GNOME's Wayland.
The Wayland packages are optional; without them SDL is built with X11 only and runs through XWayland on a Wayland desktop.

Rocky 8 additionally requires a newer compiler:
```sh
sudo dnf install gcc-toolset-13
scl enable gcc-toolset-13 bash
```

Clone and build:
```sh
git clone https://github.com/grizzlypeak3d/feather-tk.git
sh feather-tk/sbuild-linux.sh
```

## macOS

Requirements:
* Git
* Xcode
* CMake 3.31

```sh
git clone https://github.com/grizzlypeak3d/feather-tk.git
sh feather-tk/sbuild-macos.sh
```

Notes for switching between architectures:
```sh
alias arm="env /usr/bin/arch -arm64 /bin/zsh --login"
alias intel="env /usr/bin/arch -x86_64 /bin/zsh --login"
```

## Windows

Requirements:
* Git (https://git-scm.com)
* Visual Studio 2022
* CMake 3.31

Open "x64 Native Tools Command Prompt for VS 2022" from the Start menu, then:
```bat
git clone https://github.com/grizzlypeak3d/feather-tk.git
feather-tk\sbuild-win.bat
```

## Verify the build

Run the object viewer example:
```sh
# Linux / macOS
build-Release/examples/objview/objview feather-tk/etc/Objects/Bolt.obj

# Windows
build-Release\examples\objview\Release\objview feather-tk\etc\Objects\Bolt.obj
```
