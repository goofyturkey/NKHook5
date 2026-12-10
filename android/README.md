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

## Scope

The user asked for the full Windows patch inventory. The core asset pipeline
(zip, merge, mod archives, extensions, `CBaseFileIO` hooks) is implemented; the
remaining patches are tracked in the porting matrix in
[ANDROID_PORT.md](ANDROID_PORT.md) §4.
