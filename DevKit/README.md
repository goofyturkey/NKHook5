# NKHook5 Mod Dev Kit (MDK)
This folder contains all of the files you need to get started, or even port over your existing mod, to NKHook5.

# Getting started
To ensure these tools work properly, make sure you have the following installed:

1. Python 3
2. Visual Studio Code
3. NKHook5 (in your game's folder)

# Setting up the MDK
To setup the NKH5 MDK, simply open this folder in Command Prompt, and run the following command:
```
devkit.exe --setup
```
This will ask you a few questions and then close. It will create an "mdkconf.json" file, which holds the responses you gave.

# Creating a mod
To create a new mod, run the following command:
```
devkit.exe --create-mod <mod-name>
```
Replace `<mod-name>` with the name of your mod. This will create a new mod workspace containing the
vanilla assets inside of the "Vanilla" folder. It will also create a "Mod" folder which will hold all of
your mod's assets. You will notice it comes with a "modinfo.json" file, which holds the name, version, description, author(s),
and any other information about your mod. Place your custom assets here.

# Testing your mod
To test your mod, run the following command:
```
devkit.exe --run-mod <mod-name>
```
This will launch BTD5 with the specified mod loaded.

# Packaging your mod
To create a mod package to distribute your mod, run the following command:
```
devkit.exe --package <mod-name>
```
This will calculate the difference between your modded json documents (and other files), generate new stripped json
documents with only the changed fields, and then put all necessary files into a `.zip` file. You can then share the .zip
file with anyone who has NKHook5. They simply place it into the "mods" folder, and launch the game.

# Updating your mod
To update your mod, simply run the following command:
```
devkit.exe --update <mod-name>
```
This will take the dump that was last made and update the mod to have that for the Vanilla resources instead.

## Android GUI app

For an installable APK with project management, JSON editing, packaging and
file-picker import/export, see the [Android GUI app guide](../android/README.md).
The instructions below describe the separate **command-line executable**.

## Android ARM64 and ARM32

The DevKit can be built as a **native Android command-line executable** for:

| Architecture | NDK ABI | Minimum Android API |
| --- | --- | --- |
| ARM64 (AArch64) | `arm64-v8a` | 21 (Android 5.0) |
| ARM32 (ARMv7) | `armeabi-v7a` | 21 (Android 5.0) |

This command-line build is not an APK or a port of the NKHook5 game loader. The Windows-only
`NKHook5.dll` and `wininet.dll` are not built for Android. Creating/updating
projects, JSON merge testing, sprite splitting, and packaging are available;
launching the game or injecting hooks is not. An `.nkh` package still requires
the Windows NKHook5 runtime to load it. Packaging an archive alone does not
install it into the Android game.

### Cross-compiling

On a Linux or macOS build host, install **Android NDK r27 or newer**, **CMake
3.24–3.x**, Ninja, and Git. The initial configure downloads the pinned DevKit
dependencies from GitHub. All archive/compression libraries are built from
source for the selected ABI; no Windows `.lib` files or host libraries are used.

From the repository root:

```sh
export ANDROID_NDK_HOME=/absolute/path/to/android-ndk-r27c
./scripts/build-android.sh                 # both ABIs
# Or build just one:
./scripts/build-android.sh arm64-v8a
./scripts/build-android.sh armeabi-v7a
```

The executables are `build/android/<ABI>/DevKit/DevKit`. They link the C++
standard library statically, so `libc++_shared.so` does not need to be copied.
They still use Android's system libraries and cannot run on ordinary Linux.
OpenMP is optional: Android uses serial image-processing loops without an
additional OpenMP shared library. The portable archive backend supports Store,
Deflate and Bzip2, including traditional PKZIP encryption used by `.jet` files;
LZMA-compressed ZIP entries are not supported by that backend.

For a Windows build host, use the NDK CMake toolchain directly (PowerShell):

```powershell
cmake -S . -B build/android/arm64-v8a -G Ninja `
  "-DCMAKE_TOOLCHAIN_FILE=$env:ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" `
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-21 `
  -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release `
  -DNKHOOK_BUILD_RUNTIME=OFF
cmake --build build/android/arm64-v8a --target DevKit
```

Use `armeabi-v7a` in both the build directory and `ANDROID_ABI` for ARM32.
Use separate build directories for each ABI. `NKHOOK_BUILD_RUNTIME=OFF` is the
default for Android; the usual Win32 build still builds the loader by default.

### Running on a device

For an ADB-connected device (choose the ABI it supports):

```sh
adb push build/android/arm64-v8a/DevKit/DevKit /data/local/tmp/DevKit
adb shell chmod 755 /data/local/tmp/DevKit
adb shell 'cd /data/local/tmp && ./DevKit --help'
adb shell
cd /data/local/tmp
./DevKit --setup
./DevKit --create-mod MyMod
./DevKit --package MyMod nkh
```

For Termux, copy the executable into its private home directory, `chmod +x
DevKit`, then run `./DevKit`. Do not run it from `/sdcard`: shared storage is
normally mounted without execute permission. The device must support the
selected ABI; many recent ARM64 devices cannot execute ARM32 binaries.

Android setup asks for an **extracted game-data directory containing an
`Assets` folder**, not a Windows `.exe`. For example:

```text
/data/local/tmp/btd5-data/
└── Assets/
    ├── BTD5.jet
    ├── JSON/
    ├── Loc/
    └── Textures/
```

Supply your own legally obtained assets; none are distributed with the DevKit.
Preserve filename case (`Assets`, `JSON`, `BTD5.jet`, etc.). Copy/extract files
into this layout yourself; setup does not unpack APKs or OBBs. Android's app
sandbox and scoped-storage rules still apply: the terminal/ADB user must have
permission to read those assets and write the workspace. The tool does not
access another app's private data or bypass Android permissions.

Run commands from one writable workspace: `mdkconf.json`, project directories,
and output packages are relative to the current working directory.

### Validation

The `Android DevKit` GitHub Actions workflow cross-compiles the executable and
regression tests for both ABIs with NDK r27c, verifies the ELF architecture/PIE
and static C++ runtime, and uploads one artifact per ABI. It also runs the
portable regression and CLI tests on Linux. Android cross-compilation does not
execute the device binaries; to run the regression suite on a device:

```sh
adb push build/android/arm64-v8a/tests/DevKitPortabilityTests /data/local/tmp/
adb shell chmod 755 /data/local/tmp/DevKitPortabilityTests
adb shell 'cd /data/local/tmp && ./DevKitPortabilityTests'
```

To run the portable tests on a Linux host:

```sh
cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DNKHOOK_BUILD_RUNTIME=OFF -DNKHOOK_BUILD_TESTS=ON
cmake --build build/host --target DevKit DevKitPortabilityTests DevKitGuiTests
ctest --test-dir build/host --output-on-failure
```
