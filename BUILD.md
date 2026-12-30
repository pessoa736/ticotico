# Building Ticotico

The players of each version are ready to [download](https://github.com/pessoa736/ticotico/releases/latest): build it only to change it, or for a system that is not there. These instructions come from TIC-80, and the options are the same.

A few things to know first:

- Clone with `--recursive`: a build without the submodules has no git screen, or fails.
- On Linux, without the libcurl headers the build has no network: no GitHub login, no new version notice and no tic80.com.
- `-DBUILD_WITH_ALL=On` brings every language. For a quicker build, ask only for the ones you use, such as `-DBUILD_WITH_LUA=On -DBUILD_WITH_JS=On`.
- `-DBUILD_WITH_RHAI=On` brings [Rhai](https://rhai.rs), which `BUILD_WITH_ALL` leaves out: it is made in Rust, so the build needs [cargo](https://rustup.rs), 1.85 or newer, and takes its packages from the internet. It is for Linux, Windows and macOS, and the downloads for them have it.
- `-DBUILD_PRO=On` adds what TIC-80 calls the PRO version: 8 memory banks, carts saved as text and export without the editors.

## Windows

### MSVC (Microsoft Visual C++)

#### Windows 10 / 11 64-bit (x64)
This guide assumes you're running PowerShell with an elevated prompt.

- Install [Git](https://git-scm.com/download/win), [CMake](https://cmake.org/download), [Visual Studio 2022 Build Tools](https://winstall.app/apps/Microsoft.VisualStudio.2022.BuildTools) and [Ruby+Devkit 2.7.8 x64](https://github.com/oneclick/rubyinstaller2/releases/download/RubyInstaller-2.7.8-1/rubyinstaller-devkit-2.7.8-1-x64.exe) manually or with [WinGet](https://github.com/microsoft/winget-cli):
```
winget install Git.Git Kitware.CMake Microsoft.VisualStudio.2022.BuildTools RubyInstallerTeam.RubyWithDevKit.2.7
```
- Install the necessary dependencies within VS2022:
  - Launch "Visual Studio Installer"
  - Click "Modify"
  - Check "Desktop Development with C++"
  - Make sure the following components are installed:
    - Windows 10/11 SDK
    - MSVC v143 - VS 2022 C++ x64/x86 build tools (Latest)
  - Click "Modify"
- Run `ridk install` with options `1,3` to set up [MSYS2](https://www.msys2.org) and development toolchain
- Add MSYS2's [`gcc`](https://gcc.gnu.org) at `C:\Ruby27-x64\msys64\mingw64\bin` to your `$PATH` [manually](https://www.java.com/en/download/help/path.html#:~:text=Mac%20OS%20X.-,Windows,-Windows%2010%20and) or with the following PowerShell command:

```
[Environment]::SetEnvironmentVariable('Path', $env:Path + ';C:\Ruby27-x64\msys64\mingw64\bin', [EnvironmentVariableTarget]::Machine)
```

- Open a new elevated prompt and run the following commands:

```
git clone --recursive https://github.com/pessoa736/ticotico && cd .\ticotico\build
cmake -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ..
cmake --build . --config Release --parallel
```

You'll find `ticotico.exe` in `ticotico\build\bin`.

The default system layer is sokol. To build the SDL version instead, add `-DBUILD_SDL=On -DBUILD_SOKOL=Off -DBUILD_SDLGPU=On` to the `cmake` line.

#### Windows XP / Windows 7 32-bit (x86)
This is a legacy target and is not exercised by CI. The build process was tested on Windows 11 64-bit (x64); it should run on Windows 7 SP1 32-bit (x86) as well. This guide assumes you're running an elevated Command Prompt.

- Install [Git](https://git-scm.com/download/win), [CMake](https://cmake.org/download), [Visual Studio 2019 Build Tools](https://winstall.app/apps/Microsoft.VisualStudio.2019.BuildTools) and [Ruby+Devkit 2.7.8 x86](https://github.com/oneclick/rubyinstaller2/releases/download/RubyInstaller-2.7.8-1/rubyinstaller-devkit-2.7.8-1-x86.exe)
- Install the necessary dependencies within VS2019:
  - Launch "Visual Studio Installer"
  - Click "Modify"
  - Check "Desktop Development with C++"
  - Go to "Individual components"
  - Search for "v141"
  - Install:
    - C++ Windows XP Support for VS 2017 (v141) tools [Deprecated]
    - MSVC v141 - VS 2017 C++ x64/x86 build tools (v14.16)
  - Click "Modify"
- Run `ridk install` with options `1,3` to set up [MSYS2](https://www.msys2.org) and development toolchain
- Add MSYS2's [`gcc`](https://gcc.gnu.org) at `C:\Ruby27\msys32\mingw32\bin` to your `$PATH` [(guide)](https://www.java.com/en/download/help/path.html#:~:text=your%20java%20code.-,Windows%207,-From%20the%20desktop)

- Open a new elevated Command Prompt and run the following commands:

```
git clone --recursive https://github.com/pessoa736/ticotico && cd .\ticotico\build
cmake -G "Visual Studio 16 2019" -A Win32 -T v141_xp -DCMAKE_BUILD_TYPE=Release -DBUILD_SDL=On -DBUILD_SOKOL=Off -DBUILD_WITH_ALL=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ..
cmake --build . --config Release --parallel
```

You'll find `ticotico.exe` in `ticotico\build\bin`.

### MSYS2 / MINGW

#### Windows 10 / 11 64-bit (x64)
This guide assumes you're running PowerShell with an elevated prompt.

- Install [Git](https://git-scm.com/download/win), [CMake](https://cmake.org/download) and [Ruby+Devkit 2.7.8 x64](https://github.com/oneclick/rubyinstaller2/releases/download/RubyInstaller-2.7.8-1/rubyinstaller-devkit-2.7.8-1-x64.exe) manually or with [WinGet](https://github.com/microsoft/winget-cli):
```
winget install Git.Git Kitware.CMake RubyInstallerTeam.RubyWithDevKit.2.7
```
- Run `ridk install` with options `1,3` to set up [MSYS2](https://www.msys2.org) and development toolchain
- Add MSYS2's [`gcc`](https://gcc.gnu.org) at `C:\Ruby27-x64\msys64\mingw64\bin` to your `$PATH` [manually](https://www.java.com/en/download/help/path.html#:~:text=Mac%20OS%20X.-,Windows,-Windows%2010%20and) or with the following PowerShell command:

```
[Environment]::SetEnvironmentVariable('Path', $env:Path + ';C:\Ruby27-x64\msys64\mingw64\bin', [EnvironmentVariableTarget]::Machine)
```

- Open a new elevated prompt and run the following commands:

```
git clone --recursive https://github.com/pessoa736/ticotico && cd .\ticotico\build
cmake -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ..
$numCPUs = [Environment]::ProcessorCount
mingw32-make "-j$numCPUs"
```

You'll find `ticotico.exe` in `ticotico\build\bin`.

## Linux

The commands below build with GLES (`-DUSE_GLES2=On`), as the release Linux binaries do: sokol then needs the X11/Xi/Xcursor, EGL/GLES and ALSA headers. Drop that flag on a machine that can provide an OpenGL 4.3 core context (the GL build uses GLX). Pulse/audio/samplerate are optional audio backends the package lists also carry. For the SDL build instead, configure with `-DBUILD_SDL=On -DBUILD_SOKOL=Off` (and `-DBUILD_SDLGPU=On` for the GPU renderer).

### Ubuntu 22.04 / 24.04
Run the following commands from a terminal:

```
sudo apt update && sudo apt -y install build-essential cmake pkg-config git libx11-dev libxi-dev libxcursor-dev libegl1-mesa-dev libgles2-mesa-dev libasound2-dev libpulse-dev libaudio-dev libsamplerate0-dev libcurl4-openssl-dev ruby-dev rake
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel
```

Then [install it](#install).

### Arch
Run the following commands in the Terminal:

```
sudo pacman -S --needed base-devel cmake git ruby ruby-rake libx11 libxi libxcursor mesa libglvnd alsa-lib libpulse curl
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel
```

Then [install it](#install).

### Fedora 40+
Run the following commands from a terminal:

```
sudo dnf -y groupinstall "Development Tools"
sudo dnf -y install cmake git ruby ruby-devel rubygem-rake libX11-devel libXi-devel libXcursor-devel libglvnd-devel mesa-libEGL-devel alsa-lib-devel pulseaudio-libs-devel libcurl-devel
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel
```

Then [install it](#install).

### openSUSE
Run the following commands from a terminal:

```
sudo zypper refresh
sudo zypper install --no-confirm --type pattern devel_basis
sudo zypper install --no-confirm cmake git ruby ruby-devel rubygem-rake libX11-devel libXi-devel libXcursor-devel Mesa-libEGL-devel Mesa-libGLESv2-devel alsa-devel libpulse-devel libcurl-devel
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel
```

Then [install it](#install).

### Raspberry Pi OS (64-Bit)
Run the following commands from a terminal:

```
sudo apt update && sudo apt -y install build-essential cmake pkg-config git libx11-dev libxi-dev libxcursor-dev libegl1-mesa-dev libgles2-mesa-dev libasound2-dev libpulse-dev libaudio-dev libsamplerate0-dev libcurl4-openssl-dev ruby-dev rake
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel 2
```

Then [install it](#install).

The bare-metal Raspberry Pi builds (Circle) live in `src/system/baremetalpi` and are produced by the `rpi-baremetal` jobs in the build workflow.

## Mac
install `Command Line Tools for Xcode` and `brew` package manager

### Standard build (sokol)
Run the following commands in the Terminal:
```
brew install git cmake
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ..
cmake --build . --parallel
```

### Native Apple Backend (Metal / AppKit / Swift)
Ticotico also includes an optional native Apple backend built with Metal, AppKit, AVFoundation, GameController, and Swift. It is a macOS backend; it does not build for iOS or tvOS. The `-G Xcode` generator needs a full Xcode installation, not only the Command Line Tools:
```
brew install git cmake
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico
cmake -G Xcode -B build -DBUILD_APPLE=ON -DBUILD_STATIC=ON -DBUILD_RENDER_CACHE=ON -DBUILD_WITH_ALL=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build --config Release
```

To create an application icon for a development version, use the plist that the configure step generates and the icon shipped in `build/macosx`. The Xcode generator puts the binary in the `Release` configuration folder:
```
mkdir -p ~/Applications/ticotico-dev.app/Contents/{MacOS,Resources}
cp -f build/macosx/ticotico.plist ~/Applications/ticotico-dev.app/Contents/Info.plist
cp -f build/macosx/ticotico.icns ~/Applications/ticotico-dev.app/Contents/Resources
cat > ~/Applications/ticotico-dev.app/Contents/MacOS/ticotico <<EOF
#!/bin/sh
exec "$PWD/build/bin/Release/ticotico" --skip >/dev/null
EOF
chmod +x ~/Applications/ticotico-dev.app/Contents/MacOS/ticotico
```

## FreeBSD
run the following commands in the Terminal
```
sudo pkg install gcc git cmake ruby libglvnd libglu freeglut mesa-devel mesa-dri alsa-lib
git clone --recursive https://github.com/pessoa736/ticotico && cd ticotico/build
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_ALL=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ..
cmake --build . --parallel
```

Mesa looks for swrast_dri.so from the wrong path, so also symlink it:

```
sudo ln -s /usr/local/lib/dri/swrast_dri.so /usr/local/lib/dri-devel/
```

## Other platforms

- **libretro**: configure with `-DBUILD_LIBRETRO=On`.
- **Nintendo 3DS / Nintendo Switch**: devkitPro toolchains; see the `nintendo-3ds` and `nintendo-switch` jobs in `.github/workflows/build.yml`.
- **Tanmatsu / Konsool**: the ESP-IDF project in `src/system/tanmatsu` and its README.
- **Android**: the SDL build is the Gradle project in `build/android`, the sokol build is `build/android-sokol` with its `apk.sh`; see the `android` and `sdl-android` jobs in `.github/workflows/build.yml`.

## Install
- Build with `cmake --build . --parallel` and locate the binary at `ticotico/build/bin/ticotico`.
- To install system-wide run `sudo cmake --install .` from the build directory.

Ticotico can now be run with `ticotico` (if installed) or `./ticotico` (with no installation).

## Tests

```
cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=On -DBUILD_WITH_ALL=On -DUSE_GLES2=On -DCMAKE_POLICY_VERSION_MINIMUM=3.5 .. && cmake --build . --parallel
ctest --output-on-failure
```
