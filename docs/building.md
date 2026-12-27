# Building

Pick your system, copy the commands in order, and you get the game and the dedicated server in `builds/<preset>`.
Every system starts with the source:

```bash
git clone https://github.com/marek/MilitaryForces.git
cd MilitaryForces
```

`build-deps.sh` is needed once. It downloads and builds SDL2, FreeType and OpenAL Soft into `deps/`.

## Windows

1. Install [MSYS2](https://www.msys2.org/) and open its **MINGW64** shell.
2. Install the tools:

   ```bash
   pacman -S --needed git diffutils mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake \
     mingw-w64-x86_64-ninja mingw-w64-x86_64-python mingw-w64-x86_64-freetype
   ```

3. Build:

   ```bash
   misc/windows/build-deps.sh
   cmake --preset windows
   cmake --build --preset windows
   ```

FreeType comes from MSYS2 here.

## macOS

1. Install Xcode's command line tools, then CMake and Ninja with [Homebrew](https://brew.sh):

   ```bash
   xcode-select --install
   brew install cmake ninja
   ```

2. Build on an Apple processor:

   ```bash
   misc/macos/build-deps.sh arm64
   cmake --preset darwin-arm
   cmake --build --preset darwin-arm
   ```

   On an Intel Mac use `x86_64` and `darwin-x86`.

## Linux

1. Install the tools. This is for Debian and Ubuntu:

   ```bash
   xargs sudo apt-get install -y < misc/linux/packages.txt
   export CC=gcc-14 CXX=g++-14
   ```

2. Build on an Intel or AMD processor:

   ```bash
   misc/linux/build-deps.sh x86_64
   cmake --preset linux-x86
   cmake --build --preset linux-x86
   ```

   On ARM use `arm64` and `linux-arm`.

CMake must be 3.25 or newer, on every system. The compiler must support C++23.

## Run it

Put the pk3 files in a folder named `mfdata` and give the game the folder above it:

| System | Command |
|---|---|
| Windows | `builds/windows/MilitaryForces.exe +set fs_basepath <folder>` |
| macOS | `builds/darwin-arm/MilitaryForces.app/Contents/MacOS/MilitaryForces +set fs_basepath <folder>` |
| Linux | `builds/linux-x86/MilitaryForces +set fs_basepath <folder>` |

`MilitaryForcesDed` in `builds/<preset>` is the dedicated server. See [Running a server](server.md).

## Make a package

```bash
cpack --preset windows
```

Use the preset you built with. This writes `dist/militaryforces-<version>-<preset>.zip`, and on Linux also a `.deb`. The
version comes from the git tag.

The pk3 files are taken from `../assets/build/mfdata`. For another folder, add `-DMF_DATA_DIR=<folder>` to the first
`cmake` command.
