# NKHook5 for Android

A port of the [NKHook5](../../README.md) Bloons TD 5 mod loader to Android, and
a launcher app that loads BTD5 mods with it.

- **Architecture, address table, porting matrix and bring-up checklist:**
  [ANDROID_PORT.md](ANDROID_PORT.md)
- **Native loader sources:** `app/src/main/cpp/nkhook/`
- **Launcher sources:** `app/src/main/java/`

## Requirements

- JDK 17
- Android SDK: platform 34, build-tools 34.0.0
- NDK `26.3.11579264`, CMake `3.22.1`
- The **unmodified** Bloons TD 5 4.8 (`com.ninjakiwi.bloonstd5`) installed from
  Google Play

## Build

```bash
cd android
./gradlew :app:assembleDebug
# android/app/build/outputs/apk/debug/app-debug.apk
```

The first native build downloads `nlohmann/json` and `Dobby` from GitHub via
CMake `FetchContent`.

To build everything, including the Windows loader, see the repository root. This
Android project is self-contained under `android/` and does not affect the
Win32 build.

## Install & run

```bash
adb install android/app/build/outputs/apk/debug/app-debug.apk
adb push MyMod.nkh /sdcard/Android/data/com.nkhook.android/files/Mods/
```

Both `arm64-v8a` and `armeabi-v7a` are packaged and hooked, so the launcher
installs on 32-bit devices too — see [Device support](#device-support).

Then open the **NKHook5** app (not the normal game icon) and tap *Launch Bloons
TD 5*. Logs: `adb logcat -s NKHook5 NKHook5Launcher`.

## Mod format

A mod is a `.nkh` (a plain zip) with:

```
modinfo.json
Assets/<Bin>/<path>...
```

`modinfo.json`:

```json
{
  "name": "My Mod",
  "version": "1.0.0",
  "authors": ["someone"],
  "description": "What it does",
  "load_order": "ANY"
}
```

`load_order` is one of `BASE`, `FIRST`, `ANY` (default), `LAST`. Only one mod
may use `BASE`. A mod that ships `Assets/JSON/MergeIgnore.json` (a JSON array of
globs) must use `BASE`.

`<Bin>` is one of `Audio`, `Fonts`, `JSON`, `Loc`, `Scripts`, `Shaders`,
`Textures`. JSON files are merged into the vanilla file; everything else
replaces it. This is the same format the Windows loader and DevKit produce.

### Accepted extensions

| extension | what it is |
|---|---|
| `.nkh` | canonical NKHook5 format (the DevKit's own name for it) |
| `.zip` | the same container, different extension |
| `.jet` | Ninja Kiwi's ZipCrypto archive — what the DevKit's `jet` format produces, and what the game ships its own data in |

`.nkh` and `.zip` are plain zips. `.jet` entries are PKWARE-encrypted, so the
loader opens it with the engine's archive password (`JET_PASSWORD`, from
`Common/Files/JetFile.h`). A `.jet` is listed in the launcher under its file
name, because `java.util.zip` cannot decrypt ZipCrypto to read `modinfo.json`;
the native loader still reads the entry table normally.

## Device support

The APK carries `arm64-v8a` and `armeabi-v7a`.

- **64-bit devices** — fully supported. The hook address table in
  `signatures.hpp` is for the arm64-v8a `libnative.so`.
- **32-bit devices** — fully supported. `signatures.hpp` carries a second table
  for the armeabi-v7a `libnative.so`, derived by matching that binary against
  the arm64 one (RTTI vtables, pretty-function strings, then interpolation
  between the two). The 32-bit build pins a different, older Dobby
  (`e9fe7fbe…`) because Dobby master's ARM32 backend no longer builds.

  Neither the v7a `libnative.so` nor its symbol table is committed; the table is
  regenerated from the binary with `android/tools/derive-v7a-table.py`. See
  [ANDROID_PORT.md](ANDROID_PORT.md) §7.7.

If the installed game has no `armeabi-v7a` `libnative.so`, the launch fails
with an `UnsatisfiedLinkError`; that is the game's split APK not shipping a
32-bit library, not a launcher bug.

## Scope

The user asked for the full Windows patch inventory. The core asset pipeline
(zip, merge, mod archives, extensions, `CBaseFileIO` hooks) is implemented; the
remaining patches are tracked in the porting matrix in
[ANDROID_PORT.md](ANDROID_PORT.md) §4.
