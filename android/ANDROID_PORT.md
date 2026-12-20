# NKHook5 → Android port

This directory is a port of the NKHook5 mod loader to Android, plus a launcher
app that loads Bloons TD 5 mods with it.

> **Status.** The project builds: CI produces `app-debug.apk` with
> `libnkhook.so`, `libdobby.so` and `liblauncherfix.so` (see §5). The Geode-style
> rehost, the native hook layer, the zip reader, the merge engine, the
> `CBaseFileIO` hooks and the first tranche of the Windows patch inventory are
> implemented. Parts that depend on exact arm64 layouts or on addresses that the
> decompilation database does not label are written but **not verified on
> device** — they are marked `UNVERIFIED` below and in `nkhook/signatures.hpp`.
> Nothing here has been run against a real device in this environment (no
> Android SDK/NDK was available), so treat the first run as a bring-up exercise
> and read the "On-device bring-up" section.

---

## 1. The launch strategy (Geode's)

The official BTD5 APK is protected by Google Play Automatic Integrity
Protection (`com.pairip.*`): a modified or re-signed APK refuses to run. So the
loader cannot be shipped as a patched game APK.

Geode solves the same problem for Geometry Dash with a **launcher that rehosts
the game's native library inside its own process**:

1. The launcher is a separate, unmodified app (`com.nkhook.android`).
2. It reads the installed game's `libnative.so` straight out of the game APK
   (`PackageManager` → `ApplicationInfo.nativeLibraryDir`, or the split APK) and
   loads it with `System.load`. The game's code is never modified.
3. It reflects the game APK's asset path into its own `AssetManager`
   (`AssetManager.addAssetPath`), so `Assets/BTD5.jet` and the loose asset trees
   resolve to the real game files.
4. It loads a small `liblauncherfix.so` that rewrites the game library's PLT
   relocations for `fopen`/`rename` so any hardcoded game-private path lands in
   the launcher's data directory.
5. It loads `libnkhook.so` — the ported loader — which hooks the game's file
   layer and merges mod assets in.

Because the launcher supplies its own Java shell (`com.ninjakiwi.MainActivity`)
and its own `AssetManager`, the game's Java-side integrity expectations are met
by the launcher, not by a modified game APK. **This is the approach the user
asked for.**

### Why not root / ptrace / Frida?

The decompilation notes recommend attaching to a running process with
Zygisk/Frida. That works, but it needs a rooted device and a running game, and
it cannot present a clean Java shell. The Geode approach needs neither root nor
a running game. A root/ptrace path is left as a future fallback (see §7).

---

## 2. Architecture

```
com.nkhook.android                      com.ninjakiwi
├── MainActivity      (launcher UI)      └── MainActivity   (rehosted game)
├── GameLoader         ── loads ───────────────► libnative.so
├── GamePackageUtils   ── reflects ─────────────► game assets
├── ModsRepository                           ◄── up-calls (storage, device, store)
├── NKHook            (JNI)                    └── Stubs.kt (Store/License/Ads/…)
└── LauncherFix       (JNI)

libnative.so  (the real game, unmodified)
libnkhook.so
├── elf_util        find libnative, verify build id, RVA→addr, ADRP+ADD scan
├── hook            Dobby wrapper
├── loader          configure/start, mod scanning, the OpenFile/FileExists hooks
├── zip/            ZipLib slice: store/deflate + ZipCrypto, streaming reader
├── assets/         Asset, AssetSource, ModArchive, ModAssetSource, AssetServer
├── extensions/     ExtensionManager, Flags, MergeIgnore, StatusDefinitions
└── util/           Glob, MergedDocument
liblauncherfix.so    PLT rewrite of fopen/rename
```

### The hook point

The game reads every asset through
`IFile *CBaseFileIO::OpenFile(const std::string&, const CFilePolicy&, eFileOpenMode)`
(RVA `0x75934c`). For assets packed in `BTD5.jet` the returned object is a
`CUnzippedFile` (`fileContent` + `fileSize`). The hook:

1. calls the original to get the vanilla object;
2. reads the vanilla bytes from `BTD5.jet` itself (streaming, through the
   reflected `AssetManager`);
3. asks `AssetServer` for the merged asset (vanilla + mods, JSON merged with
   `MergedDocument`);
4. replaces `fileContent`/`fileSize` in place and returns the object.

This is exactly what the Windows `CZipFile::LoadFrom` patch does; hooking
`OpenFile` instead lets one hook cover every code path and avoids needing the
unlabelled `C_ZipArchive::LoadFrom`.

### Hook-point alternatives

The Windows tree actually serves assets in **`CZipFile::LoadFrom`** (`_LoadFrom`);
its `CBaseFileIO::OpenFile` patch only calls `LoadFrom` for side effects and then
returns the original `CFile` (see `NKHook5/Patches/CBaseFileIO/OpenFile.cpp`). Two
other candidates exist on Android and are worth trying if the `OpenFile`
approach does not take:

| hook | argument | notes |
|---|---|---|
| `CBaseFileIO::OpenFile` `0x75934c` | `IFile*` return | **implemented.** One hook covers all paths. |
| `C_ZipArchive::Init` `0x8843a8` | archive path | labelled, but `Init` only opens the archive; the entry read is elsewhere. |
| `AAssetManager_open` / `AAsset_read` | asset path | the Android-specific path btd5_nx intercepts. Would need a rebuilt zip, not per-entry merges. |

`C_ZipArchive::LoadFrom` itself is **unlabelled** in the decomp database, so it
cannot be hooked without a disassembly pass on the reference binary.

---

## 3. Address table (Android 4.8, arm64-v8a `libnative.so`)

**One table per ABI.** The game ships two Android ABIs, and they are separate
binaries: an RVA that is right for arm64-v8a is meaningless for armeabi-v7a.
`nkhook/signatures.hpp` therefore holds one table per ABI, selected by
`__aarch64__`; `start()` refuses to hook when `sig::kArchSupported` is false.
Everything below is the **arm64-v8a** table; the v7a table is derived and
maintained as described in §7.7.

Reference binary — **verify before using**:

| field | value |
|---|---|
| package | `com.ninjakiwi.bloonstd5` |
| version | 4.8, versionCode `1022593` |
| size | 12,016,952 |
| sha256 | `1bcd20a71877ab25c0a05f0bebfd0ed6addd27c224c2f4b012865f58eb98230a` |
| build id | `b77ff25b0b85415b` |
| NDK | r25b (clang 14.0.6), static libc++ |

Source: `btd5-Decomp` → `btd5/symbols/android-4.8/{functions,vtables,typeinfo}.csv`.

| RVA | symbol | state |
|---|---|---|
| `0x75934c` | `CBaseFileIO::OpenFile` | labelled |
| `0x7598e8` / v7a `0x4e4e08` | `CBaseFileIO::FileExists` | **recovered** |
| `0x758b10` / `0x75a730` | `CBaseFileIO` ctor / dtor | labelled |
| `0x759ae0` / `0x759c48` / `0x759f58` | `FileDelete` / `FileCopy` / `FileRename` | labelled |
| `0x77d670` / `0x77d998` / `0x77ea28` | `CFile` ctor / `Open` / `ReadBytes` | labelled |
| `0x77f904` / `0x77ff64` | `DroidFileIO` ctor / `GetFreeDiskSpace` | labelled |
| `0x8843a8` | `C_ZipArchive::Init` | labelled |
| `0xb36de0` / `0x8853e0` | `CUnzippedFile` vtable / dtor | labelled |
| `0xb01440` / `0x384488` | `CBloonsTD5Game` vtable / dtor | labelled |
| `0xb2cbf0` / `0xb2fb78` / `0xb2fc80` | `CBaseFileIO` / `CFile` / `DroidFileIO` vtables | labelled |
| `0x4713a8` / `0x4713f0` | `Economy::AddCash` / `SpendCash` | labelled |
| `0x799920` | `CEventManager::Dispatch` | labelled |
| `0x5c54cc` | `CGameScreen::ProcessGame` | labelled |
| `0x401858` / `0x402278` | bloon popped / leaked | labelled |
| `0x43ed64` / `0x441010` | tower placed / upgraded | labelled |

`CBaseFileIO::FileExists` is **not** in the database, but it was recovered from
the binary instead of guessed again. The earlier candidate — "first unlabelled
function after `OpenFile`", `0x75967c` (v7a `0x4e4c78`) — is the **zip opener**
that `OpenFile`'s policy dispatch calls (arm64 `0x75967c` calls `0x88413c` →
`0x8841f8` → `0x884ecc`, the `LoadFrom` chain; it returns an `IFile *`). It has
exactly one caller, `OpenFile`. Hooking it as a `bool`-returning function made
`OpenFile` return the hook's `true` — i.e. `1` — and the game then faulted on
`ldr r0, [r0]` with `r0 == 1` as soon as a mod supplied the asset.

The real `FileExists` is `0x7598e8` (v7a `0x4e4e08`): it takes three arguments
(`this`, path, policy), walks the same per-policy entry list as `OpenFile`, and
returns `0`/`1` (`mov w0, wzr` / `mov w0, #1`; v7a `movs r0, #0` / `#1`). It has
hundreds of callers (54 in the v7a text), which is what an existence probe
should have.

`nfw::string` is `std::basic_string<char, char_traits<char>,
newframework_allocator<char>>` (`NKHook5/Util/NewFramework.h`). The allocator
is stateless, so it occupies no storage and the layout is identical to the
`std::string` our own code is compiled with — both sides use the NDK's libc++.
The hooks therefore read game strings through `const std::string&`; this is
layout-safe and is never written through.

`BTD5.jet` password: `Q%_{6#Px]]` (`Common/Files/JetFile.h`). **Unverified for
4.8** — the decomp notes say the password is a string in the library but do not
record it. If `BTD5.jet` fails to parse or every entry reports a CRC mismatch,
this is the first thing to check.

---

## 4. Porting matrix — the Windows patches

Scope requested: **everything**. `NKHook5/Patches/PatchManager.cpp` applies 31
patches (nine more are commented out upstream). This is the full inventory and
its Android status. "Folded" means the behaviour lives in `loader.cpp` rather
than a patch class, because it needs the archive reader or the merge engine.

| Windows patch | Android target | status |
|---|---|---|
| `CApp::Init_Debugger_Patch` | — | dropped (no WinMain debugger check) |
| `CApplyStatusEffectTask::Fire` | unlabelled | blocked (a) |
| `CBaseFileIO::FileExists` | `0x7598e8` / v7a `0x4e4e08` | **done** |
| `CBaseFileIO::OpenFile` | `0x75934c` / v7a `0x4e4a14` | **done** |
| `CBasePositionableObject::Constructor` | commented out upstream | n/a |
| `CBloon::Update` | unlabelled | blocked (b) |
| `CBloonFactory::Constructor` | `0x38b75c` / v7a `0x2088f0` | **done** |
| `CBloonsBaseScreen::Init` | unlabelled | blocked (c) |
| `CBloonsTD5Game::Constructor` | folded into `loadMods()` | **done** |
| `CBloonsTD5Game::LoadAssets` | folded into `bootstrapExtensions()` | **done** |
| `CCollectableTask::Clone` / `Update` | unlabelled | blocked (a) |
| `CDGSplashScreen::Init` | unlabelled | blocked (c) |
| `CEffectTask::FireAt` / `ReadTask_Patch` | unlabelled | blocked (a) / dropped (d) |
| `CFlagStringConvertor::LoadCategory` | `0x37c92c` / v7a `0x1fcc48` | **done** |
| `CFlagStringConvertor::StringToFlag` | `0x379d78` / v7a `0x1faab0` | **done** |
| `CFlagStringConvertor::FlagToString` | `0` on both ABIs | blocked (e) |
| `CPlayerProfileV1::InternalLoad` | `0x47dbf0` / v7a `0x2bc784` | blocked (f) |
| `CProjectile::Clone` / `Update` / `ConstructorA` | unlabelled | blocked (a) |
| `CSettingsScreen::InitLayout` / `Input` / `Process` | unlabelled | blocked (c) |
| `CTextureManager::GetSpriteInfoPtr` | `0x84f148` / v7a `0x595ae4` | blocked (g) |
| `CTowerFactory::Constructor` | `0x3d2e30` / v7a `0x23d5e4` | **done** |
| `CTowerFactory::GetTowerName` | unlabelled | blocked (e) |
| `CWeapon::Fire` | unlabelled | blocked (b) |
| `CWeaponFactory::Constructor` | `0x387eb0` / v7a `0x204f50` | **done** |
| `CWeaponFactory::ParseTask` | unlabelled | blocked (a) |
| `CZipFile::LoadFrom` | folded into the `OpenFile` hook | **done** |
| `C_GameSFXManager::Play` | `0x4337fc` / v7a `0x28591c` | blocked (f) |
| `GLRenderLayer::Draw` | commented out upstream | n/a |
| `OpenGL::Swapbuffers` | — | dropped (Windows GL) |
| `Screens::GetScreenForParadigm` | — | dropped (x86 naked asm) |
| `Unknown::CrtMalloc` / `WinMain` / `GetDeltaLock60FPS` | — | dropped (Windows runtime) |

### Why the rest are blocked

Nothing below is a porting oversight; each names the missing input.

* **(a) Needs `ClassesEx`.** `CProjectile`, `CCollectableTask`, `CWeaponFactory`
  and the status-effect tasks carry extra fields (`NO_OGC`, `ALWAYS_UPDATE`,
  `COLLECT_METHOD`, …) that upstream appends by hooking the CRT allocator and
  handing out oversized objects. On Android the allocator is libc++'s
  `operator new`; substituting a larger object there means hooking a symbol the
  game does not export and guessing the game's own `sizeof` for every class.
  The Windows `ClassesEx` headers are x86 layouts anyway.
* **(b) Needs the class layout.** `CBloon::Update` and `CWeapon::Fire` only
  read a frame counter and a config field, but the offsets are x86 and were
  never recovered for either Android ABI.
* **(c) Needs `CBaseScreen`'s layout.** `CBloonsBaseScreen::Init`,
  `CDGSplashScreen::Init` and the `CSettingsScreen` trio call
  `StartUsingAsset` / touch screen state through `CBaseScreen`, whose
  `boost::shared_ptr` members are 8 bytes on x86 and 16 on arm64. The offsets
  must be re-derived per ABI before any of them can be hooked.
* **(d) `CEffectTask::ReadTask_Patch`** writes an x86 `mov eax, imm32`
  (`B8 00 00 00 00`) over the game's code. There is no ARM equivalent of that
  patch, and the Windows tree has it enabled but the target is unlabelled.
* **(e) No symbol.** `FlagToString` and `GetTowerName` have no labelled
  counterpart in the decomp database on either ABI, so their RVA stays `0` and
  `Apply()` skips them.
* **(f) Needs the class layout.** `CPlayerProfileV1` (a 46 KB `InternalLoad`)
  and `C_GameSFXManager` (a `std::vector` of `S_SFXItem`) are large classes
  whose Android field offsets are unknown.
* **(g) `CTextureManager::GetSpriteInfoPtr` is addressed but its struct is not
  the Windows one.** Disassembly of the v7a `AddSpriteInfoStruct`
  (`0x593238`) and `GetSpriteInfoPtr` (`0x595ae4`) shows the sprite map's value
  object carrying a reference count at `+0xac`; `SSpriteInfo`/`CTexture` in
  `NKHook5/Classes` are x86 reconstructions (`texture` at `+0x04`,
  `texture_name` at `+0x14`) and do not match. Hooking on those offsets would
  read garbage, so the patch is held until the Android structs are recovered.
  `SheetsExtension` itself **is** ported (`extensions/Extensions.cpp`) and
  parses `Assets/Textures/sheets.json`; only the lookup hook is missing.

### The patch layer

`nkhook/patches/` mirrors `NKHook5/Patches/`:

- `IPatch.hpp` -- name + `Apply()`; the hook itself comes from `nkhook/hook.hpp`.
- `PatchManager.cpp` -- `ApplyAll()`, in upstream order, logging each result.
- `FactorySingletons.cpp` -- records the three factory instances.
- `FlagRegistration.cpp` -- injects mod flag names into the game's name tables.
- `extensions/Extensions.cpp` -- the ported extension set, now including
  `SheetsExtension` (parses `Assets/Textures/sheets.json`).
- `util/FlagManager.{hpp,cpp}` -- the ported `NKHook5/Util/FlagManager`.

A patch whose RVA is still `0` in `signatures.hpp` is skipped with a log line,
so enabling a newly reverse-engineered target is a one-line change and a bad
address cannot be hooked by accident. Setting an RVA back to `0` is the kill
switch for a patch that misbehaves on device.

`CBaseFileIO::OpenFile`, `CBaseFileIO::FileExists`, `CZipFile::LoadFrom`,
`CBloonsTD5Game::Constructor` and `CBloonsTD5Game::LoadAssets` are not in the
patch list: they are folded into `nkhook/loader.cpp`, because they need the
archive reader and the merge engine rather than a bare hook.

The gameplay addresses that *are* labelled (cash, events, bloon pop/leak,
tower place/upgrade) are in `signatures.hpp`; wiring them is mechanical once the
core pipeline is verified on device.

---

## 5. Build

Requires JDK 17, the Android SDK (platform 34, build-tools 34.0.0), NDK
`26.3.11579264` and CMake `3.22.1`. `./gradlew` is included.

```bash
cd android
./gradlew :app:assembleDebug
# -> android/app/build/outputs/apk/debug/app-debug.apk
```

The native build fetches `nlohmann/json` (v3.11.3) and `Dobby` (pinned commit)
with CMake `FetchContent`, so the first build needs network access to
`github.com`.

Dobby is patched as it is fetched (`cmake/patch-dobby.cmake`, run from
`CMakeLists.txt` right after `FetchContent_MakeAvailable`). Its master branch
does not build against a current NDK/LLVM unchanged; four independent fixes:

| file | problem | fix |
|---|---|---|
| `closure_bridge_arm64.asm` | addresses the handler with Mach-O `@PAGE`/`@PAGEOFF`, which clang's ELF path rejects (`invalid symbol kind for ADRP relocation`) | `bl cdecl(common_closure_bridge_handler)` |
| `common/os_arch_features.h` | `make_memory_readable` calls `OSMemory`, but `platform.h` (which declares it) is in an include cycle with this header, so the declaration is not reliably visible | call `mprotect` directly |
| `…/Linux/ProcessRuntime.cc` | `a.start` / `b.start` — `MemRange::start` is a method | `a.start()` / `b.start()` |
| `…/Linux/ProcessRuntime.cc`, `elf/dobby_symbol_resolver.cc` | `module.load_address` — the `RuntimeModule` field is called `base` | `.base` |
| `…/ExecMemory/code-patch-tool-posix.cc` | `#include "core/arch/Cpu.h"` — the header does not exist anywhere in Dobby | drop the stale include |

The script is idempotent: a replacement that is already in place is reported and
skipped, so CMake reconfiguring against an already-populated `FetchContent`
tree is safe.

Every replacement is verified and the configure fails if a template stops
matching, so a Dobby update cannot silently reintroduce a breakage.

CI does the same on every push: `.github/workflows/android.yml` uploads the APK
as an artifact and posts a `::notice` annotation listing the packaged `lib/`
entries and the `aapt` package/version/native-code lines, so a green run is
verifiable without opening the sign-in gated log viewer.

`app-debug.apk` contains `lib/<abi>/libnkhook.so`, `liblauncherfix.so` and
`libdobby.so` for **both** `arm64-v8a` and `armeabi-v7a`. (`libdobby.so` is
Dobby's own `SHARED` target, packaged alongside the `dobby_static` that
`libnkhook.so` actually links; it is unused but harmless.)

Both ABIs are hooked. They pin different Dobby commits — see §3 and §7.7.

## 6. Run

1. Install the **unmodified** BTD5 4.8 from Google Play (`com.ninjakiwi.bloonstd5`).
2. Install `app-debug.apk` (the launcher).
3. Push mods into the selected game's mod dir (see §9):

   ```bash
   adb push MyMod.nkh "/sdcard/NKHook5/Bloons TD 5/Mods/"
   ```

   With All files access not granted, use
   `/sdcard/Android/data/com.nkhook.android/files/Bloons TD 5/Mods/`
   instead. The legacy shared `Mods` folders are still scanned as a fallback.

   A mod is a `.nkh` with `modinfo.json` at the root and asset entries under
   `Assets/<Bin>/…` — the same layout the Windows loader and DevKit produce.
   `.nkh` is a plain zip, and `.zip` is accepted as an alias: the container is
   identical, so the extension is the only thing the launcher filters on.

   The reader is separator-agnostic: the DevKit's `ZipBase::WriteEntry` stores
   entry names with `\` (it rewrites `/`), because on Windows `fs::path::operator/`
   also yields a backslash, while the Android asset server looks up `/`. Both
   resolve (see `nkhook/zip/minizip.cpp`).
4. Open the **NKHook5** app (not the normal game icon) and tap *Launch Bloons TD 5*.

Logs: `adb logcat -s NKHook5 NKHook5Launcher`.

## 7. On-device bring-up

Order of likelihood for first-run failure:

1. **BTD5.jet password / container.** If `zip: no EOCD found` or every entry
   fails, the 4.8 archive is not a plain ZipCrypto zip. Extract the real
   password string from `libnative.so` and check whether the container has a
   header before the first local file header.
2. **`CUnzippedFile` layout.** The Windows class layout is known exactly
   (`NKHook5/Classes/CUnzippedFile.h`, with `static_assert`s):

   ```
   x86   0x00 vptr | 0x04 fileContent | 0x08 FileReadResult (0x10)
         0x18 fileSize | 0x1C nfw::string filePath            sizeof 0x38
   ```

   The binary's layout was recovered from the code, not predicted: the arm64
   `CUnzippedFile` constructor allocates 0x40, stores the content pointer at
   +0x08 and the size at +0x20, and the destructor reads the string flag at
   +0x28 and its heap pointer at +0x38; v7a `CZipFile::LoadFrom` allocates
   0x28, stores content at +0x04 and size at +0x18, and constructs the string
   at +0x1c. So arm64 is `content 0x08, size 0x20, path 0x28, sizeof 0x40`
   (the Windows `0x08/0x30/0x38/0x50` prediction is wrong) and ILP32 is
   `content 0x04, size 0x18, path 0x1C, sizeof 0x28` (not the Windows 0x38 —
   the game's libc++ `std::string` is 12 bytes on ILP32, not MSVC's 24). The
   selection is `#if defined(__LP64__)`
   in `loader.cpp`. `probeLayout()` tries the prediction first and logs
   `predicted offsets confirmed`; if it logs `predicted offsets FAILED` it
   fell back to scanning the object for a pointer to the vanilla bytes paired
   with a `u32` equal to their length. Either way the chosen offsets are logged,
   so a wrong guess is visible immediately.
3. **`FileExists` RVA.** Resolved — see §7.10. `0x75967c` was the zip opener,
   not `FileExists`; the real one is `0x7598e8` (v7a `0x4e4e08`).
4. **Java up-calls.** `libnative` may `FindClass` a shell class this port does
   not provide, or call a method with a different signature. `adb logcat` will
   show `NoSuchMethodError`. Add the class/method to `com/ninjakiwi/Stubs.kt`.
5. **`libnative.so` dependencies.** `GameLoader` parses `DT_NEEDED` and loads
   siblings from the game APK; if a dependency lives outside it, add a copy
   step.
6. **pairip / integrity.** If the native library itself enforces integrity
   (rather than the Java shell), the rehost will fail. The fallback is a root
   path: `ptrace`/`Zygisk` into the real game process and inject `libnkhook.so`
   there. The hook layer is identical; only the loader's entry point changes.
7. **Frame loop / black screen.** `nativeTick()` is the engine's per-frame
   entry point: one call updates, renders and presents. It is a `RegisterNatives`
   callback, so *Java* has to call it — the engine does not start its own frame
   thread. `com/ninjakiwi/MainActivity.kt` declared the method but never called
   it, so the engine never left its init path and the window stayed black on
   device (in both the `hooks=true` and `hooks=false` runs). The fix is
   `startFrameLoop()`, a `Choreographer` callback that re-posts itself and calls
   `nativeTick()` while `surfaceReady`. Startup order matches the Switch
   reimplementation: `nativeSurfaceCreated` → `nativeResize` → `nativeResume` →
   tick. If the screen is black with no abort and no `nativeTick failed` in
   logcat, the loop is not running (check that `surfaceChanged` fired and that
   `stopFrameLoop` was not set by an early `onPause`).

### 7.6 Diagnostics: file log, crash report, hook switch

A native fault in a hook kills the process, and `adb logcat` is not always
available, so the port carries its own reporting:

* **`NKHook.setLogPath`** (`cpp/nkhook/log.cpp`) opens `nkhook5.log` in the
  app's **external** files dir (`getExternalFilesDir(null)`, falling back to
  internal storage) and mirrors every `NKH_LOG*` line to it with `write(2)`,
  flushed per line. Internal storage is not reachable from a file manager or
  over MTP on current Android, which is why the external dir is the primary
  target. The crash handler also falls back to deriving the package name from
  `/proc/self/cmdline` and opening the same file if `setLogFile` was never
  called or failed.
* The launcher's **View log** shows the file in a dialog whose text is
  selectable (`setTextIsSelectable`), with **Copy** (clipboard), **Share**
  (`ACTION_SEND`) and a separate **Save log to Downloads** button
  (`MediaStore.Downloads` on API 29+) so the report can leave the device
  without a cable. The path is printed on the launcher screen.
* **Crash handler** (`cpp/nkhook/crash.cpp`) is installed from `JNI_OnLoad`. On
  `SIGSEGV`/`SIGBUS`/`SIGILL`/`SIGABRT`/`SIGFPE` it appends the signal, the
  faulting address (`siginfo->si_addr`), the PC/LR/SP — each resolved against
  the module map, so `libnative.so+0x1234` is directly comparable with
  `signatures.hpp` — and a `backtrace()`. It then restores the default handler
  and re-raises, so Android still writes a tombstone.
* **Hook switch** (`LauncherSettings.hookEnabled`, the launcher's
  "Enable mod hooks" checkbox) calls `NKHook.setEnabled(false)`, which makes
  `start()` resolve and report on `libnative.so` but install nothing. If the
  game then runs, the fault is in the rehost (the `libnative` + Java-shell
  rehost), not in a hook; if it still dies, the crash report says where.

`start()` also logs the ABI, pointer width, `libnative` base/size/path, the
hook targets, and the first 12 `OpenFile` / `FileExists` calls with their paths
and results, so the log shows which request was in flight when the process died.
(The Java side's own `Log` lines — `DT_NEEDED` loading, `AssetManager`
reflection — go to logcat only.)

### 7.7 armeabi-v7a: Dobby and the address table

The 32-bit build is compiled, packaged and hooked. Two things had to be solved;
both are done, and both are re-derivable from the tools in `android/tools/`.

**(a) Dobby's ARM32 backend.** Dobby's 2023 refactor
(`jmpews/Dobby@a588a0df35`, "Refactor? Yes") replaced the `CodeBuffer` assembler
backend with `CodeMemBuffer` and migrated the arm64 and x64 paths — but deleted
`source/MemoryAllocator/CodeBuffer/` while `core/assembler/assembler-arm.h`
still includes `code_buffer_arm.h` from it. The ARM sources are left half
migrated: `assembler-arm.h` and the ARM relocation code use the *old* API
(`buffer_`, `SetRealizedAddress`, `GetBufferSize()`, `Copy()`), while
`trampoline_arm.cc` already uses the *new* one (`CodeMemBuffer::Copy()`, which
does not exist either). Restoring the deleted header is not enough — the API
mismatch runs through six files.

So the v7a build does **not** pin master. It pins the last pre-refactor commit,
`e9fe7fbecae47a2287e761080f8b1133cc22e8fa`, which still carries the complete
ARM32 path and needs none of the arm64 source patches in
`cpp/cmake/patch-dobby.cmake` (the `@PAGE`/`@PAGEOFF` closure-bridge fixups are
Mach-O/ELF-ARM64 only). `CMakeLists.txt` selects on `ANDROID_ABI`; the arm64
branch is unchanged. The pin has to be a full clone, not `GIT_SHALLOW` — that
commit is not the tip of any branch, so a shallow fetch cannot resolve it.

ARM32 has one further requirement that is easy to get wrong: **the hook
addresses must carry the Thumb bit**. Dobby decides Thumb vs ARM from bit 0 of
the address it is handed, and the whole v7a `libnative.so` is Thumb-2. An even
address makes it relocate the prologue as ARM instructions and plant an ARM
branch, which faults the first time the game calls the hooked function. Every
RVA in the v7a table is an even code address, so `nkhook::hookRva` sets bit 0
on `__arm__` before calling `DobbyHook` (which strips it back out). Without
that, the loader installs seven broken hooks and the game dies on the first
asset request — with or without mods.

One ARM32-specific source patch is needed: `external/logging/logging/logging.h`
defines `Logger::Shared()` in the header without `inline`, so every Dobby source
that includes it emits a strong definition. A static archive tolerates that, but
a link does not — `libnkhook.so` dies with
`duplicate symbol: Logger::Shared()`. `cpp/cmake/patch-dobby-arm32.cmake` marks
the function `inline` (the `gLogger` it returns is already an inline variable),
which fixes `libnkhook.so` and Dobby's own `SHARED` target alike.

**(b) The address table.** `btd5-Decomp` recovered arm64 only, so the v7a table
is derived by matching the v7a binary against the arm64 one. All three signals
live in `android/tools/`:

* `arm32-vtables.py` walks the v7a `.data.rel.ro` and prints every vtable's
  address, `offset_to_top`, typeinfo and slots. Joining that against
  `btd5-Decomp`'s `vtables.csv` on (class, slot) — **primary vtable only**
  (`offset_to_top == 0`); a multiply-derived class reuses slot numbers in its
  secondary vtables for unrelated functions — gives an exact arm64 ↔ v7a pair
  per virtual function. 1,416 vtables have a readable RTTI name.
* `name-transfer.py` scans every v7a function's literal pool for a rodata
  string containing a `Class::Method(` token and matches it against
  `functions.csv`. The v7a binary still contains the pretty-function strings
  (`"IFile *CBaseFileIO::OpenFile(const std::string &, …)"`), so any function
  that logs or asserts under its own name is named exactly. 366 unambiguous
  matches.
* `derive-v7a-table.py` merges the two into ~3,800 exact anchors, interpolates
  between the bracketing anchors for anything uncovered, and snaps to the
  nearest `.ARM.exidx` function start. `thumb-emulate.py` resolves the
  `ldr rX,[pc,#imm]` + `add rX,pc` idiom so a candidate can be checked by
  disassembling it: the right vtable installed, the right name string
  referenced, or the right tail-call target.

Run it (`capstone` is the only dependency — `pip install capstone`; the two
CSVs come from `btd5-Decomp`'s `btd5/symbols/android-4.8/`):

```bash
python3 android/tools/derive-v7a-table.py \
    /path/to/libnative_v7a.so functions.csv vtables.csv
```

The output is the `#else` branch of `signatures.hpp`. Entries are tagged
`EXACT` (anchor) or `DERIVED` (interpolated, then confirmed by disassembly);
every `DERIVED` value in the committed table was confirmed that way — e.g.
`CBaseFileIO_CCTOR` installs the `CBaseFileIO` vtable, `Economy_SpendCash`
computes `max(cash - d, 0)` and tail-calls `CEventManager::Dispatch`, and
`CFlagStringConvertor_Lookup` is the only binary-search-and-compare routine
between the two anchors around it.

The v7a `libnative.so` itself must not be committed — it is the game's
copyrighted binary. Derive on a machine that has the game installed.

Also re-derived, both from the binary rather than the ABI:

* `kLibNativeSize` — the file size, 8,685,808.
* `kLibNativeBuildId` — the `NT_GNU_BUILD_ID` note, which is what
  `verifyLibNative` compares (as a prefix, so a truncated note is fine).
  `kLibNativeSha256` is the file hash and is not used by the guard.

These already follow from the ABI rather than the binary, so they need no
re-deriving:

- `CUnzippedFile` offsets — the loader picks the ILP32 prediction
  (`fileContent = 0x04`, `fileSize = 0x18`, `filePath = 0x1C`) under
  `#if !defined(__LP64__)`, and `probeLayout()` falls back to scanning the
  object if that is wrong.
- `JET_PASSWORD` — a property of the archive format, shared by both ABIs.
- `launcher-fix.cpp` reads `DT_PLTREL` and handles ARM32's `REL` relocations
  instead of assuming `RELA`.
- `AAssetReader` uses the `*64` entry points so a 32-bit `off_t` cannot
  overflow on a large `BTD5.jet`.
- `elf_util.cpp`'s `findVtableReference()` has no ARM32 branch (it returns 0);
  that helper only serves the not-yet-ported "new file" feature in §8.
- `InterceptEntry` zero-inits (`patch-dobby-arm32.cmake`). Dobby's constructor
  leaves `relocated_addr` etc. uninitialised, and `DobbyHook` ignores a
  relocation failure — so a failed relocation would otherwise surface as a call
  through garbage. `hook.cpp` additionally refuses to install a hook whose
  trampoline came back null.

Everything above is compile-checked: all `cpp/**` sources build clean for
`arm-linux-gnueabihf` (32-bit pointers), which is how the ILP32 paths were
validated.

### 7.8 The Java shell libnative expects (recovered RegisterNatives tables)

`libnative.so` does not use JNI name lookup for its callbacks: it calls
`RegisterNatives` with plain `JNINativeMethod` arrays stored in `.data.rel.ro`.
The fn pointers are `R_ARM_ABS32` relocations against `.dynsym`, so a raw
pointer scan finds nothing — the tables only become readable once the REL
entries are applied. Recovering them is what fixes the Java shell's exact
surface: a method the game registers that the class does not declare makes
`RegisterNatives` fail for the whole class.

`com/ninjakiwi/MainActivity` — 24 entries (`android/app/src/main/java/com/ninjakiwi/MainActivity.kt`
declares all of them):

| method | signature |
|---|---|
| `useImmersiveMode` | `(FF)Z` |
| `nativeBackPressed` | `()V` |
| `nativeLoad` | `(Lcom/ninjakiwi/MainActivity;Ljava/lang/Object;)V` |
| `nativeLowMemory` | `(I)V` |
| `nativeOrientationChanged` | `(I)V` |
| `nativePause` / `nativeResume` / `nativeTick` / `nativeUnload` | `()V` |
| `nativeResize` | `(II)V` |
| `nativeSurfaceCreated` | `(Landroid/view/Surface;II)V` |
| `nativeSurfaceDestroyed` | `()V` |
| `nativeTouchEnded` / `nativeTouchCancelled` / `nativeTouchStarted` | `(FFI)V` |
| `nativeTouchHeld` | `(FFIZ)V` |
| `nativeGainedAudioFocus` | `()V` |
| `nativeLostAudioFocus` | `(Z)V` |
| `nativeGetPublicKey` | `()Ljava/lang/String;` |
| `nativeOnActivityResult` | `(IILandroid/content/Intent;)V` |
| `nativeNotificationReceived` | `(Z)V` |
| `nativeDeepLinkURI` | `(Ljava/lang/String;)V` |
| `nativeInputKeyDown` / `nativeInputKeyUp` | `(II)V` |

`com/ninjakiwi/Store` — 6 entries, all named `_native_*Callback`
(`_native_itemCallback`, `_native_initCallback`,
`_native_updateTransactionCallback`, `_native_updateSubscriptionCallback`,
`_native_cancelTransactionCallback`, `_native_completeRestoreCallback`).

A third table of 11 `nativeOnRewardedVideoAd*` / `nativeOnInterstitialAd*`
methods is registered by `C_IronSourceNative::Init` (`IronSource.cpp`), so its
owner is `com/ninjakiwi/IronSourceInterface`; `Stubs.kt` declares all eleven.

A fourth table of 4 — `nativeKeyDown (II)V`, `nativeBackSpace ()V`,
`nativeInputTextChanged (Ljava/lang/String;)V`, `nativeKeyboardHidden ()V` — is
registered by `CDroidKeyboard::CDroidKeyboard()` (`DroidKeyboard.cpp`) on the
activity class. The Switch port documents the contract: the Java side reports
the field's *whole* text, then "hidden".

#### Up-calls (GetMethodID)

RegisterNatives is only half the surface. The engine also builds a `CJavaClass`
from the activity and resolves individual methods by name **and** JNI
signature. `0x501868` is the GetMethodID wrapper (`ldr.w r4,[r1,#0x84]; blx r4`
after a `GetObjectClass` of the cached activity); `0x527aec` and `0x527550` are
generic "build the name/sig on the stack, resolve, call" trampolines. A miss
throws `NoSuchMethodError`; the engine's next JNI call then trips CheckJNI and
aborts. This is what killed the first armv7 bring-up: `nativeSurfaceCreated`
resolved `getInternalStoragePath`, the method did not exist, and the following
`GetMethodID` was a fatal "called with pending exception".

Every name/signature pair below was recovered by disassembling the GetMethodID
site and resolving its PC-relative literal pair
(`ldr rX,[pc,#imm]` + `add rX,pc`, pool = `((ldr+4)&~3)+imm`, target =
`pool_word + add_addr + 4`). Sites verified this way:

| method | signature | site |
|---|---|---|
| `getBundleName` | `()Ljava/lang/String;` | `0x4d6930` |
| `quitApplication` | `()V` | `0x4dd7e8` |
| `openURL` | `(Ljava/lang/String;)I` | `0x4fdbb4` |
| `copyToClipboard` | `(Ljava/lang/String;)V` | `0x4fdc48` |
| `hasClipboardTextEntry` | `()I` | `0x4fdcb2` |
| `pasteFromClipboard` | `()Ljava/lang/String;` | `0x4fdd04` |
| `startSendIntent` | `(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V` | `0x4fddd2` |
| `getDeviceBootTime` | `()J` | `0x4fdf88` |
| `showMessageBox` | `(Ljava/lang/String;Ljava/lang/String;)V` | `0x4fe116` |
| `getUniqueID` | `()Ljava/lang/String;` | `0x4fe1e4` |
| `getLanguageCode` | `()Ljava/lang/String;` | `0x4fe32e` |
| `setScreenCanTimeout` | `(Z)V` | `0x4fe418` |
| `getInternalStoragePath` | `()Ljava/lang/String;` | `0x500046` |
| `getExternalStoragePath` | `()Ljava/lang/String;` | `0x500058` |
| `getCacheStoragePath` | `()Ljava/lang/String;` | `0x500068` |
| `getValueFromKey` | `(Ljava/lang/String;Ljava/lang/String;I)I` | `0x50d430` |
| `storeKeyValuePair` | `(Ljava/lang/String;Ljava/lang/String;I)V` | `0x50d550` |
| `showRewardedVideo` | `(Ljava/lang/String;)V` | `0x5241b8` |
| `isRewardedVideoAvailable` | `(Ljava/lang/String;)Z` | `0x5242d8` |
| `initAdQuality` | `(Ljava/lang/String;Ljava/lang/String;Z)V` | `0x524896` |
| `ScheduleNotifications` | `(JLjava/lang/String;Ljava/lang/String;I)V` | `0x572d90` |
| `CancelNotifications` | `()V` | `0x572da2` |
| `Init` (Notifications) | `()V` | `0x572db8` |
| `setGroupSummaryText` | `(ILjava/lang/String;)V` | `0x572dd4` |
| `GetFirebaseToken` | `()Ljava/lang/String;` | `0x572df4` |
| `RegisterForPushNotifications` | `()V` | `0x572de4` |
| `onActivityResult` | `(IILandroid/content/Intent;)V` | `0x576e5e` |
| `SubmitAchievement` | `(Ljava/lang/String;F)V` | `0x57740c` |
| `getAppSetId` | `()Ljava/lang/String;` | `0x5d0ae2` |
| `requestProductInfo` | `([Ljava/lang/String;[Ljava/lang/String;)I` | `0x50e6a2` |
| `requestPurchase` | `(Ljava/lang/String;Ljava/lang/String;ZZ)I` | `0x50e6b6` |
| `requestRestorePurchases` / `requestSubscriptions` / `refreshPurchases` | `()I` | `0x50e6ce`…`0x50e6ea` |
| `terminate` | `()V` | `0x50e714` |
| `consumeOrders` / `acknowledgeOrders` | `([Ljava/lang/String;)I` | `0x50e738`, `0x50e7f6` |
| `verifyPayload` | `(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I` | `0x50e80a` |
| `missingGoogleOrderId` | `(Ljava/lang/String;Ljava/lang/String;I)V` | — |
| `check` (LicenseChecker) | `(Ljava/lang/String;)V` | `0x51bbd0` |
| `loadMusic` (MainActivity) | `(Ljava/lang/String;)Lcom/ninjakiwi/CustomMediaPlayer;` | `0x504998` |
| `unloadMusic` / `playMusic` / `playMusicNoLoop` / `pauseMusic` | `(Lcom/ninjakiwi/CustomMediaPlayer;)V` | `0x5049aa`…`0x5049d4` |
| `setVolume` | `(Lcom/ninjakiwi/CustomMediaPlayer;F)V` | `0x5049e2` |

The music block is resolved on the **activity** class (`0x5048ae` does
`GetObjectClass` on the cached activity), and the parameter type is
load-bearing: `Any` would emit `Ljava/lang/Object;` and `GetMethodID` would
miss. The signatures are built at runtime from a `(%s)%s` format with the
literals `Ljava/lang/String;` and `Lcom/ninjakiwi/CustomMediaPlayer;`.

Three more `RegisterNatives` tables bind plain native methods, so those classes
must declare them too (a miss throws `NoSuchMethodError`, and CheckJNI turns
the pending exception into a fatal abort on the engine's next JNI call):

| class | method | signature |
|---|---|---|
| `LicenseChecker` | `nativeLicenseResult` | `(II)V` |
| `Notifications` | `Notifications_PushNotesRegistrationSuccessful` | `(Ljava/lang/String;)V` |
| `PlayServicesInterface` | `PlayServices_LoginCompleted` | `(ILjava/lang/String;)V` |
| `PlayServicesInterface` | `PlayServices_GotPlayerDetails` | `(Ljava/lang/String;Ljava/lang/String;)V` |

`nativeLicenseResult` is the engine's `ox94jnabared` (`0x51b89c`): it maps
`result` 1 -> state 2 (denied), -1 -> state 0 (error), anything else -> state 1
(allow), then `strd state, reason, [obj+4]`. `LicenseChecker.check` therefore
calls `nativeLicenseResult(0, 0)` to report the LVL "licensed" state.

`DroidStoreInterface::_InitStoreInterface` also resolves `<init> (Z)V` on the
**chosen** backend class (`GoogleStore` / `AmazonStore` / `NoStore`), and
constructors are not inherited — each backend declares its own `(Z)V`
constructor.

Return types for the rest of the engine's numeric method table (`getActivity`,
`getAdID`, `getExecutablePath`, `getMemoryUsage`, `getNetworkType`,
`getVersionNumber`, `getTotalSystemMemoryInBytes`, `getScreenSizeInches`,
`mkdirs`, `loadMusic`, `playMusic`, …) are taken from the table itself:
1xx object, 2xx int, 3xx long, 4xx double, 5xx boolean, 6xx void. They are
declared in `MainActivity.kt` even though the v7a binary never resolves them,
because the same source compiles for arm64.

Fields the engine looks up with GetFieldID (`vtable+0x178`):

| class | field | type |
|---|---|---|
| `MainActivity` | `WINDOW_SERVICE` | `Ljava/lang/String;` (`"window"`) |
| `MainActivity` | `SDK_INT` | `I` |
| `Store$Product` | `ID`, `Name`, `Description`, `Price`, `CurrencyCode` | `Ljava/lang/String;` |
| `Store$Order` | `sProductID`, `sPayload`, `sSig`, `sToken` | `Ljava/lang/String;` |
| `Store$Order` | `nPurchaseState` | `I` |
| `Store$Order` | `bIsAcknowledged` | `Z` |
| `PlayServicesInterface$PlayerDetails` | `playerID`, `displayName` | `Ljava/lang/String;` |

`nativeLoad` is worth calling out: its second parameter is declared `Object`,
but libnative passes it straight to `AAssetManager_fromJava`, which reads
`AssetManager.mObject` off it. The rehosted activity must therefore be handed
the **game's** `AssetManager` (`GameLoader.gameAssetManager()`, reflected from
the installed package), not `activity.getAssets()` and not the activity itself
— `GetIntField` on an `Activity` with an `AssetManager` field ID is a fatal
CheckJNI field access, which is an ART `LOG(FATAL)` and a SIGABRT. This was the
first armv7 startup crash (fixed in `3188ae9`/`6318185`). The second, and
current, one is the missing up-call surface described above.

The class-name strings present in the binary are exactly: `MainActivity`,
`Store`, `Store$Order`, `Store$Product`, `GoogleStore`, `AmazonStore`,
`NoStore`, `LicenseChecker`, `GoogleLicenseChecker`, `PlayServicesInterface`,
`PlayServicesInterface$PlayerDetails`, `IronSourceInterface`, `NKAttribution`,
`Notifications`.

`NKAttribution` is resolved by `nk_udid.cpp`, whose wrapper caches the class in
a global and resolves three methods by name+signature: `hasInfo ()Z`
(v7a `0x5d0a76` / arm64 `0x8a209c`), `getAppSetId ()Ljava/lang/String;`
(v7a `0x5d0b04` / arm64 `0x8a2138`) and `requestAppSetID ()V`
(v7a `0x5d09fe` / arm64 `0x8a2008`). `hasInfo` was missing from the Java shell,
so `GetMethodID` threw `NoSuchMethodError`; the wrapper does not clear the
pending exception, and the engine's next JNI call turned it into a fatal
CheckJNI abort. On device this appeared as a flood of
`NoSuchMethodError: no non-static method
"Lcom/ninjakiwi/NKAttribution;.hasInfo()Z"` immediately before a SIGSEGV in
`libnative.so` when a mod-modified area was opened.

### 7.9 Licensing: the state machine and the spoof

`CGoogleLicensing` is the engine's licence state machine. Its two named
functions (recovered by `name-transfer.py`, so they are exact arm64 <-> v7a
pairs) are:

| function | arm64 | armeabi-v7a |
|---|---|---|
| `void CGoogleLicensing::Init()` | `0x7a518c` | `0x51b90c` |
| `virtual void CGoogleLicensing::StartLicenseCheck(const std::string &)` | `0x7a54f0` | `0x51bb8c` |

`Init` is what calls `RegisterNatives` for `nativeLicenseResult` (its only
caller is the `CGoogleLicensing` factory at `0x51b8e0` / `0x7a5140`).
`StartLicenseCheck` builds the literals `check` and `(Ljava/lang/String;)V`,
sets state 3 ("checking") and calls `CJavaClass::Call_impl` — the up-call the
Java stub answers. The state lives at `[this + 4]` (1 licensed, 2 denied,
3 checking, 0 error) with the reason at `[this + 8]`; the v7a accessors are
`0x51bcf5` (reason), `0x51bcf9` ("state != 3"), `0x51bd03` ("state == 0").

`CMainMenuScreen_Phone::Process` (`vf17`: `0x73e68c` arm64, `0x4d178c` v7a)
has the failure path that opens `LicenseScreen`. The arm64 and v7a compilers
laid the block out differently, so the guards are not the same instructions:

* **arm64.** `Process` reads its screen state at `[this + 0x2a0]` and dispatches
  at `0x73ef80`: `==3` → `0x73f080`, `==1` → `0x73f048`, non-zero (i.e. 2) →
  `0x73f758`. `0x73f758` re-checks the licensing object at `[this + 0x70]`
  through vtable slots 3 and 4 (`0x7a56dc` = "state != 3", `0x7a56ec` =
  "state == 0") with `tbz w0,#0,0x73f850` at `0x73f768` and
  `tbnz w0,#0,0x73f850` at `0x73f77c`. The fall-through at `0x73f780` is the
  failure block: it builds the `"LicenseScreen"` string, logs
  `************* App has failed license check *************` (`.rodata`
  `0x2034d0`) and pushes the screen.
* **armeabi-v7a.** `Process` reads the same screen state at `[this + 0x154]`
  and dispatches at `0x4d1de0`: `==3` → `0x4d1ee6`, `==1` → `0x4d1eb0`,
  non-zero (2) → `0x4d241a`. `0x4d2482` calls `0x444208`
  (`ldr r0, [r0, #0x78]; bx lr`) and `0x4d2486` does `cbnz r0, +0x5c` to skip
  the failure block at `0x4d2488`.

`patches/LicenseSpoof.cpp` answers the check natively, so the Java round-trip
is not load-bearing:

* `StartLicenseCheck` is hooked and replaced — nothing reaches Java.
* `Init` is hooked with a trampoline, so `RegisterNatives` still happens, and
  the state is forced to 1 afterwards.
* The guard branch immediately before the failure block is overwritten with an
  unconditional branch to the same target: `0x4d2486` (`cbnz` → 2-byte `b.n`
  `0xE02E`) on v7a, `0x73f77c` (`tbnz` → 4-byte `b` `0x14000035`) on arm64.
  Both make the failure block unreachable, so the main menu never opens
  `LicenseScreen`.

The arm64 addresses were derived from the arm64 `libnative.so` (12,016,952
bytes, sha256 `1bcd20a7…98230a`, build-id `b77ff25b0b85415b`, NDK r25b), which
is the binary `signatures.hpp` already documents; the v7a half was derived
earlier by name-transfer. The two `CGoogleLicensing` hooks plus the gate patch
cover both ABIs.

### 7.10 The "opens a mod area, then SIGSEGV at address 0x1" crash

Symptom (v7a build, licence spoof already in place): selecting an area that a
mod touches dies with

```
SIGSEGV, fault addr 0x1, pc = libnative.so + 0x525af4
```

`0x525af4` is `ldr r0, [r0]` inside `CJSONWrapper::ReadValue`, three
instructions after `bl CBaseFileIO::OpenFile` (`0x525aea`). So `OpenFile`
returned `1`, and the game dereferenced it as an `IFile *`.

`OpenFile` itself can only return `0` or a pointer — every one of its policy
handlers returns one of those. The `1` came from the **file hook**: the
`FileExists` hook was installed on `0x4e4c78`, which is not `FileExists` but
the zip opener `OpenFile`'s own policy dispatch calls. Its hook returns
`bool`, so `server->Has(path)` being true for a mod-supplied asset made the
opener "return" `1`, which `OpenFile` accepted as the opened file
(`cmp fp, #0; bne`) and handed back. The game then read the object pointer of
address `1`.

Two independent fixes, both needed:

1. **`CBaseFileIO::FileExists` re-targeted** to the real function (`0x7598e8` /
   `0x4e4e08`, see §3). It is no longer a `bool` hook on a pointer-returning
   function.
2. **`isCUnzippedFile` dereferences.** It compared the *object pointer* against
   the `CUnzippedFile` vtable address instead of the object's first word, so it
   was false for every real object and the in-place rewrite that serves mod
   assets never ran. Mod replacements were therefore silently ignored.

A guard was also added so a non-null `OpenFile` result that is not an object
inside `libnative` is logged and replaced with `null` (which the game already
handles as "not found") instead of being handed back, and the crash handler now
dumps the last 48 `OpenFile`/`FileExists` calls — path, policy and raw return
value — so a fault of this shape can be attributed to a call without a device
debugger.

### 7.11 Black screen after leaving and returning

Symptom: pressing home (or switching apps) and coming back leaves a black
screen; touches do nothing, but the process is alive.

Two independent defects in `com.ninjakiwi.MainActivity`, both on the
pause/resume path:

1. **`surfaceReady` was never cleared.** `surfaceDestroyed()` only called
   `nativeSurfaceDestroyed()`; the next `surfaceChanged()` therefore took the
   "already ready" branch and issued only `nativeResize(w, h)`. The engine kept
   presenting to the surface that had just been destroyed.
2. **A stale stop flag could kill the frame loop for good.** `startFrameLoop()`
   did `if (frameLoopActive) return` *before* clearing `stopFrameLoop`.
   `onPause` sets the flag and `onResume` calls `startFrameLoop()`; if the
   Choreographer callback queued by the previous resume had not run yet,
   `frameLoopActive` was still true, so `onResume` returned early and left the
   stop flag set. The queued callback then ran, saw the flag, and killed the
   loop without re-posting -- and nothing ever started it again.

`nativeLoad` is now also guarded by `engineLoaded`: it is the one-time data
initialisation (it takes the activity and the AssetManager, not a surface), and
running it again on every surface recreation re-ran the whole load against a
dead surface. `haltFrameLoop()` cancels the queued Choreographer callback via
`removeFrameCallback`, so the loop state is deterministic across a pause/resume.

### 7.12 Bloons Monkey City (`com.ninjakiwi.monkeycity`)

The launcher rehosts a second game with the same treatment. Both Ninja Kiwi
titles are built from one engine and one Java shell -- `libnative.so` registers
its natives on `com/ninjakiwi/MainActivity` in both -- but they are separate
binaries, so every address in §3/§7 is only valid for the game it was recovered
from. `nkhook/signatures.hpp` therefore carries a `GameSig` per game and the
loader picks one at runtime (`NKHook.configure(..., gameId)`), which also
selects the asset archive and the accepted build.

| | Bloons TD 5 | Bloons Monkey City |
| --- | --- | --- |
| package | `com.ninjakiwi.bloonstd5` | `com.ninjakiwi.monkeycity` |
| supported build | 4.8 (1022593) | 1.13 (1022447) |
| archive | `Assets/BTD5.jet` | `Assets/data.jet` |
| arm64 file / span | 12,016,952 B | 22,412,664 B / 23,906,200 B |
| arm64 build id | `b77ff25b0b85415b` | `8f0c6c5d2277c728d8b11c73bcf85e07bd7ae09b` |
| v7a file / span | 8,685,808 B | 14,656,816 B / 15,500,932 B |
| v7a build id | `83ae8c1c70122496` | `dcfe9d052cfa6bbea0ed1a5bf9a87c8951cae5e2` |

Recovered Monkey City values (all confirmed against the two reference
`libnative.so` files):

- `CBaseFileIO::OpenFile` -- arm64 `0xb6ce90`, v7a `0x8beb2c`. Both are the
  function that references its own pretty string
  (`IFile *CBaseFileIO::OpenFile(...)`) and the
  `Attempted to open file (%s) in write mode ...` literal, and both dispatch
  through `[this]`'s vtable before comparing the mode against 4/2.
- `CUnzippedFile` vtable -- arm64 `0x153eb28`, v7a `0xddda00` (RTTI typeinfo
  `0x153eba0` / `0xddda3c`). The destructor (`0xcb2cc0` / `0x9b0adc`) frees
  `[this+8]` / `[this+4]`, the size getter (`0xcb2d98` / `0x9b0b5a`) reads
  `[this+0x20]` / `[this+0x18]`, and the path getter (`0xcb2d90` / `0x9b0b56`)
  returns `this+0x28` / `this+0x1c` -- i.e. exactly the predicted LP64/ILP32
  layouts, so `kPredicted*` needs no per-game variant.
- `CGoogleLicensing::Init` -- arm64 `0xbbff74`, v7a `0x8fb96c`;
  `CGoogleLicensing::StartLicenseCheck` -- arm64 `0xbc02fc`, v7a `0x8fbc58`.
  The state field is `[this+8]` (arm64) / `[this+4]` (v7a), matching the
  existing `kStateOffset`; `GetReason` (`0xbc04b4`) reads `[this+0xc]`, so
  `kReasonOffset` is right too. There is no `LicenseScreen` in this game, so
  the licence-failure gate is 0 and that patch is skipped.
- `CBaseFileIO::FileExists` is absent from this engine build (no pretty string,
  no symbol), so `fileExistsHook` is not installed; it is diagnostics-only.
- Factory constructors -- arm64 tower `0x687940` / weapon `0x68a330` / bloon
  `0x68e700`, v7a tower `0x4ef3f0` / weapon `0x4f1f80` / bloon `0x4f63d4`.
  These are the functions `CBloonsTD5Game::LoadContent` calls right after
  allocating each factory (v7a call sites `0x4ed906` / `0x4ed914` / `0x4ed922`,
  allocation sizes `0x84` / `0x68` / `0x64`). Each writes its base vtable from
  a PC-relative literal first (tower `0x4ef404` -> `0xdb43e0`,
  `CBaseFactory<STowerInfo, CBaseTower>`) and then overwrites it with the
  concrete vtable through a GOT global:

  ```
  ldr rX,[pc,#imm]; add rX,pc; ldr rY,[rX]; add rY,#8; str rY,[this]
  ```

  The literal holds `GOT slot - pc_of_add`: the tower ctor's
  `ldr r2,[pc,#-0x10c]` at `0x4ef568` resolves to `0xde6ba8`, whose content is
  `0xdb581c`, and `+8` is the `CTowerFactory` vtable `0xdb5824`. The upgrade
  (`0x4f7218`, called at `0x4ed93e`, alloc `0x54`, vtable `0xdb58fc`) and
  bloon-ability (`0x4f732c`, called at `0x4ed9f2`, alloc `0x64`, vtable
  `0xdb53d8`) constructors are not hooked -- nothing needs their `this` -- but
  they are recorded in `signatures.hpp` so the mapping stays complete.
- `CFlagStringConvertor::RegisterCategory` -- arm64 `0x696140`, v7a `0x4fc758`
  (25 call sites, all in the per-category registration functions);
  `CFlagStringConvertor::Lookup` -- arm64 `0x6831f8`, v7a `0x4ebcdc`, which
  calls the v7a `GetCategoryPtr` `0x4ebed8` (the counterpart of arm64
  `0x6834f8`, called from `0x6831f8`).

Two things had to change to make a second game possible at all:

- **The size guard.** `verifyLibNative` compared the mapped PT_LOAD span
  against the file size with a fixed 1 MiB tolerance. Monkey City's `.bss` is
  1.5 MiB (arm64) / 0.8 MiB (v7a), so the arm64 build would have been rejected
  as "wrong game version". The tolerance now scales with the binary (12.5%,
  1 MiB floor); the build id remains the authoritative check.
- **The Java shell.** `com.ninjakiwi.MainActivity` now reads an `EXTRA_GAME_ID`
  intent extra and answers `getBundleName()` / `getVersionNumber()` /
  `getVersionName()` from it, so the engine is told the package and version of
  the game it was actually borrowed from. The launcher offers one button per
  entry in `Constants.games` and remembers the selection.
- **The Monkey City shell classes.** Monkey City's engine resolves two classes
  BTD5's does not, and registers four `PlayServicesInterface` methods where
  BTD5 registers two. `Stubs.kt` therefore also provides `NKLoginWebView`
  (`<init> ()V`, `showWithQuery (Ljava/lang/String;IIII)V`,
  `injectJavascript (Ljava/lang/String;)V`, `show ()V`, `hide ()V`,
  `setImmersiveFlags ()V`, plus the four `RegisterNatives` entries
  `ManualClose` / `DidHide` / `LoginFailed` / `UrlRequested`) and
  `NKUserCentrics` (`<init> ()V`, `configureOptions (Ljava/lang/String;Z)V`,
  `showConsentUI (Z)V`, plus the five `RegisterNatives` entries).
  `PlayServicesInterface` gains `PlayServices_FriendsCompleted` /
  `PlayServices_SendInvitesCompleted` / `PlayServices_ReceivedInvite`, and
  `MainActivity` gains `nativeRatingPromptResult (I)V` (registered by
  `C_PlatformRatingInterface` on the cached `MainActivity` class) and the
  five-`String` `showRatingPrompt` overload.
  `GetPlayerDetails` / `GetFriendDetails` are the one place the games disagree:
  BTD5 resolves both as `()V`, Monkey City resolves them returning
  `PlayServicesInterface$PlayerDetails`. The JVM separates the two by
  descriptor, so the void functions stay and the object-returning forms are
  emitted under the same names through renamed property getters.

`LauncherFix` needs no per-game table: Monkey City's `libnative.so` contains no
`/data/data/...` literal at all (only the bare package name, in a JNI class
path), so its PLT rewrite simply has nothing to match.

## 8. Fidelity notes / known simplifications

- `ServeXML` ports `ReflectedDocument` (`util/Xml/ReflectedDocument.cpp`):
  the mod's `.xml` (or vanilla, if the mod has none) is parsed with rapidxml,
  every same-named `.rxml` is applied to it, and the re-serialised document is
  handed back. `rapidxml 1.13` is vendored under
  `nkhook/thirdparty/rapidxml-1.13` (copied from `Common/thirdparty`) so the
  Android project stays self-contained. Include `rapidxml_ext.hpp`, not
  `rapidxml_print.hpp`: the stock print header relies on MSVC's later template
  lookup and does not compile on GCC/Clang without the forward declarations
  `rapidxml_ext.hpp` adds.
- rapidxml's `parse<0>` parses **in place**, so the document is copied into a
  mutable, null-terminated buffer first. `rapidxml::print(…, doc, 0)` is used
  for output, which keeps the indenting the Windows build produces.
- **Vanilla bytes come from the file object, not from re-reading the archive.**
  The Windows port hooks `CZipFile::LoadFrom` and copies `pAsset->fileContent`
  into `vanillaData` (`NKHook5/Patches/CZipFile/LoadFrom.cpp`), so it never has
  to find the file again. The Android port hooks the higher-level
  `CBaseFileIO::OpenFile` and originally re-read the asset from `BTD5.jet` (and
  then the APK's loose `assets/`). The localisation documents are in neither:
  the game builds them some other way, so `readVanilla()` returned empty, the
  layout probe bailed out on the empty buffer, and `openFileHook` returned the
  object untouched — which looks exactly like "the mod loads but its text does
  not". `readObjectContent()` now reads `fileContent`/`fileSize` back out of the
  `CUnzippedFile` itself, mirroring `LoadFrom`.
- `<Insert>` copies the operation's **text value** into the new node, not its
  child elements (`allocate_node(…, curOp->value())` in
  `Common/Util/Xml/ReflectedDocument.cpp`). So
  `<Insert node="Entry" id="new"><Text>Mod text</Text></Insert>` yields an empty
  `<Entry id="new"/>`; write `<Insert node="Entry" id="new">Mod text</Insert>`,
  or nest a `<Select>`/`<Insert>` under it. This is the Windows behaviour, not
  a porting bug.
- `StatusDefinitionsExt` is a stand-in: the class does not exist in the
  NKHook5 tree, so `LoadAssets.cpp`'s status-flag bootstrap is approximated.
- Mod *new* files (not present in `BTD5.jet`) are served by fabricating the
  `CUnzippedFile` (`makeUnzippedFile` in `loader.cpp`). The game's constructor
  is not labelled, but `CZipFile::LoadFrom` shows the shape: `operator new`
  with the object size, vtable at `+0x00`, content at `+0x04`/`+0x08`, size at
  `+0x18`/`+0x20`, and a `nfw::string` constructed at `+0x1c`/`+0x28`. The
  object size is **0x28 on ILP32** (not the 0x38 the Windows class has — the
  game's libc++ string is 12 bytes there, not MSVC's 24) and 0x40 on LP64. Our
  `std::string` has the same libc++ layout, so the game's destructor interprets
  the field correctly; if a future toolchain grows the string past the space
  the game reserved, the field is left zeroed (short form, nothing freed)
  rather than overflowing the allocation.
- The constructor itself was *not* recovered, so the fabricated object is
  built field-by-field rather than by calling game code. If a mod-added file
  ever misbehaves, the first thing to check is the `filePath` string: find the
  constructor by scanning for a function that stores `base + 0xb36de0`/`base +
  0x827c20` into `[r0]` and call it instead.
- The Windows tree is itself incomplete (`StatusDefinitionsExt` missing, several
  patches commented out); this port mirrors its intent, not its bugs.

## 9. Save data and mods live in shared storage

The engine resolves its storage through the activity: `getInternalStoragePath`
(`0x500046`), `getExternalStoragePath` (`0x500058`), `getCacheStoragePath`
(`0x500068`), plus `getStorageDirectory`/`getSaveDirectory`/`getDataDirectory`
in the shell. `com.ninjakiwi.MainActivity.internalPath()` used to answer
`filesDir`, which is correct but invisible: progress dies with the app and
cannot be copied off the device.

`com.nkhook.android.Storage` now answers with `/storage/emulated/0/NKHook5`
(`Storage::ROOT_DIR_NAME`), a top-level folder next to `Download`. Each game
gets its own subfolder inside it — `NKHook5/Bloons TD 5` and
`NKHook5/Bloons Monkey City`, from `Constants.Game.saveDirName` — so two
rehosted games never share a save or a mod list. Three things consume it:

- `internalPath()` in the game activity, so every Java up-call that asks for a
  save path points at the selected game's folder;
- `LauncherFix.setDataPaths(game.privateDataDir, saveRoot)` in
  `GameLoader.prepare`, so the *native* `fopen`/`rename` redirection
  (`launcher-fix.cpp`) lands in the same place for saves the engine writes
  without asking Java;
- `Storage.modsDirs`, so each game reads `NKHook5/<game>/Mods`.

`Storage.saveRoot(context, game)` creates the per-game folder if it is missing:
the engine writes straight into it with `fopen()` and does not make parents.

### Permission

Shared storage is not writable on request:

| Android | requirement |
|---|---|
| 29 (Q) | `requestLegacyExternalStorage` (manifest) + `WRITE_EXTERNAL_STORAGE` runtime |
| 30+ (R) | `MANAGE_EXTERNAL_STORAGE`, granted in Settings → Apps → All files access |

`Storage.isPublicRootUsable()` does not trust any of that: it runs a real
`mkdirs()` + write + delete in the target folder, because that is exactly what
the game's `fopen()` will be allowed to do. If the probe fails,
`Storage.baseRoot()` falls back to `getExternalFilesDir(null)` (no permission,
but wiped on uninstall), and the launcher UI says so and offers the grant. The
result is cached; `Storage.refresh()` drops the cache, and the launcher calls it
in `onResume` so a grant made in Settings is picked up on the way back.

### Mods follow the same root

`Storage.modsDirs(context, game)` returns `<NKHook5>/<game>/Mods` first. After
it come the pre-split locations — `<NKHook5>/Mods` and
`<external files dir>/Mods` — which both games shared before saves and mods
were separated; they are still scanned so a mod already dropped there keeps
loading. `ModsRepository.listMods` scans all of them and de-duplicates by file
name (the earlier directory wins), so a mod in the game's own folder shadows a
stale copy in the legacy one.

`NKHook.configure` takes a `;`-separated list of directories — Android paths
never contain `;` — and `loadMods()` scans each in turn, skipping ones that do
not exist yet.

### Notes

- `getExternalStoragePath()` / `getExternalFilesPath()` still answer the app's
  external files dir, not the save root: those are the "external storage"
  queries, and pointing them at a subfolder of the same volume would be a lie
  the engine could trip over.
- The game's `getCacheStoragePath()` is left as `cacheDir`; caches are not
  saves and are safe to lose.
