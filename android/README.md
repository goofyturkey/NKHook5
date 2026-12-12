# NKHook5 DevKit for Android

An installable **native Android app**, not a terminal wrapper or WebView. The
Java UI calls the existing C++ DevKit through JNI. The command-line build is
still available separately.

## What you can do

- **Projects:** import game assets, create/select projects, refresh Vanilla
  assets and import a replacement ZIP of mod assets.
- **Editor:** browse project JSON, open Mod or Vanilla JSON, validate/save
  changes, edit `modinfo.json`, and preview a saved JSON merge.
- **Build:** package `.nkh`, encrypted `.jet`, AssetBundles, or full project-source ZIPs.
- **Logs:** view native diagnostics and progress after an operation completes,
  copy logs and export the most recently built archive through Android's file
  picker.

Long operations run on one background worker, not the UI thread. Rotation does
not restart a running operation and editor drafts survive Activity recreation.
Keep the app open during imports/builds: there is no foreground service, and
Android can kill background processes. Editor drafts and logs are in memory;
save edits before closing the app.

This app **does not inject hooks, launch the game, install mods into another
app, bypass scoped storage or port the Windows NKHook5 loader**. `.nkh` files
still need the Windows loader. Sprite splitting remains available in the CLI;
it is not exposed in this first GUI version.

## Get an APK

The repository's **Android DevKit** workflow includes an **Android GUI APKs**
job. On a successful run, download the `NKHook5-DevKit-Android-APKs` artifact.
It contains debug-signed APKs:

- `app-arm64-v8a-debug.apk` — ARM64 phones/tablets.
- `app-armeabi-v7a-debug.apk` — 32-bit ARMv7 devices.
- `app-universal-debug.apk` — both native ABIs in one APK.

Android 5.0 / API 21 or newer is required. Recent ARM64-only phones need the
ARM64 or universal APK; they cannot run ARMv7-only apps. Enable installation
from your chosen file manager when prompted, then install **one** APK. The
workflow does not publish to Google Play or produce production-signed releases.
Unrelated CI debug keystores can differ between builds: if Android refuses an
update due to a signature mismatch, **export all work before uninstalling** the
previous build. Production signing requires a separately managed signing key.

## First launch

1. Prepare an **unencrypted ZIP** of legally obtained game assets. Its root
   must contain `Assets/` (or Android's lowercase `assets/`):
   ```text
   game-data.zip
   └── Assets/
       ├── BTD5.jet
       ├── JSON/
       ├── Loc/
       └── Textures/
   ```
   An encrypted `.jet` may be inside that folder. Do not select an APK/OBB or a
   ZIP with an extra wrapper directory; the app does not unpack game installers.
2. In **Projects**, tap **Import game-assets ZIP** and choose the ZIP using the
   system file picker. The app copies the files into its private workspace.
3. Enter a project name and tap **Create project**. Choose it in **Current
   project**. Names allow letters, numbers, interior spaces, hyphens and
   underscores (up to 64 characters).
4. In **Editor**, use **Browse project JSON**, or enter a relative path such as
   `JSON/Towers/DartMonkey.json`. Open falls back to Vanilla until you save a
   Mod copy. Choose `modinfo.json` to change the mod name, version and authors.
5. Tap **Validate & save JSON**. Merge preview uses the **saved** files and
   displays its output in **Logs**, not unsaved editor text.
6. In **Build**, choose a format, build, then tap **Export latest package** and
   choose a destination. This is how files leave the private app workspace.

To import custom textures or other assets, use **Import mod-assets ZIP**. The
ZIP should contain `JSON/`, `Textures/`, `Loc/`, etc., optionally inside a `Mod/`
folder. **This replaces the project's entire Mod folder**; it does not merge
with existing assets. Build/export a project-source ZIP first if you need a backup.
A project-source ZIP exported by the packager includes the complete project,
including Vanilla assets and metadata. Keep it private if it contains
copyrighted game data. To prepare a mod-assets import from it, extract only
`<Project>/Mod/` and ZIP its contents; the importer does not restore a complete
project-source archive.

### Storage and safety

- No storage-manager, internet or root permissions are requested. Document
  access is granted only to files you choose in the system picker.
- All work is under the app's private `files/workspace` directory. Uninstalling
  the app deletes that directory. Export packages/source files before uninstalling.
- Imports are staged before replacing existing folders and recover an
  interrupted swap on next launch. Parent/absolute paths are rejected.
- Limits: 50,000 ZIP entries, 512 MiB per entry, 2 GiB total uncompressed input,
  1 MiB per JSON editor document and 2,000 entries in the JSON browser. Larger
  JSON collections can still be opened using a manually entered path.
- Importing data plus copying Vanilla files for projects can use several times
  the ZIP size. Leave enough free storage. Invalid imports leave the previous
  imported directory intact.
- Native logs are capped; the GUI log retains recent output. An error means the
  build may be incomplete; only successful builds are offered for export.
- The portable archive backend supports Store, Deflate and Bzip2 with PKZIP
  encryption, not LZMA-compressed ZIP entries.

## Build locally

Use Android Studio with **JDK 17**, Android SDK platform **35**, NDK
**27.2.12479018**, CMake **3.22.1**, and Git. Gradle 8.9 and Android Gradle Plugin
8.7.3 are pinned in this project. On a machine with normal internet access:

```sh
sdkmanager 'platforms;android-35' 'build-tools;35.0.0' \
  'cmake;3.22.1' 'ndk;27.2.12479018'
cd android
./gradlew :app:assembleDebug :app:lintDebug
# Windows: gradlew.bat :app:assembleDebug :app:lintDebug
```

Set `ANDROID_HOME` to your SDK, or create `android/local.properties` containing
`sdk.dir=/absolute/path/to/Android/Sdk`. Output is in
`android/app/build/outputs/apk/debug/`. Both ABIs and a universal APK are built.
All native dependencies are built as position-independent code. The app links
libc++ statically and opts into the NDK r27 flexible-page-size support.

To install via ADB:

```sh
adb install android/app/build/outputs/apk/debug/app-universal-debug.apk
adb shell am start -n com.nkhook.devkit/.MainActivity
```

`assembleRelease` produces unsigned release APKs. No release credentials are
stored in the repository.

## Validation

CI builds and lints the APKs, verifies their signatures and bundled native ABIs,
compiles the CLI for ARM64/ARMv7, and runs host-side tests. It does not boot an
ARM Android emulator. Before distribution, device-test the full import → create
→ edit → package → export flow, rotation during a build, low-storage failures,
and picker cancellation on both architectures.

Host-side checks from the repository root:

```sh
./scripts/test-android-files.sh  # JDK required; ZIP safety/recovery/copy tests
cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DNKHOOK_BUILD_RUNTIME=OFF -DNKHOOK_BUILD_TESTS=ON
cmake --build build/host --target DevKit DevKitPortabilityTests DevKitGuiTests
ctest --test-dir build/host --output-on-failure
```

`DevKitGuiTests` exercises the same synchronous operations called by JNI:
projects, JSON browsing/editing/metadata, all package formats, log capture,
repeated builds, workspace/path isolation, failed archive opening, and unsafe
`.jet` entries. Java workspace tests cover SAF-independent import/export logic.
