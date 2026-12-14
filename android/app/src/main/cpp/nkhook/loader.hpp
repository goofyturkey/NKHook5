#pragma once
// loader.hpp -- the Android port of NKHook5's mod loader.
//
// Lifecycle (Geode-style rehost):
//   1. The launcher loads the game's unmodified libnative.so.
//   2. The launcher loads libnkhook.so and calls nkhookConfigure/start.
//   3. start() resolves libnative's load bias, verifies the 4.8 build, then
//      hooks CBaseFileIO::OpenFile / FileExists.
//   4. The first asset request scans <modsDir>, builds the AssetServer source
//      list, and from then on every request is merged through it.

#include <android/asset_manager.h>

#include <cstdint>
#include <string>

#include "signatures.hpp"

namespace nkhook {

// Called from Java once libnative is loaded. `modsDir` is the directory the
// launcher shows in its mod list; `assetManager` is the launcher's AssetManager
// (already extended with the game APK's asset path). `gameId` selects which
// game's address table, archive path and identity check the loader uses.
void configure(const std::string& modsDir, const std::string& dataDir,
               AAssetManager* assetManager, sig::GameId gameId);

// Resolve libnative and install hooks. Safe to call once.
bool start();

// Enable/disable hooking. With hooking off, start() still resolves and reports
// on libnative but installs nothing, so the game runs unmodified -- useful to
// tell a hook fault apart from a fault in the rehost itself.
void setEnabled(bool enabled);

// True once start() has installed the hooks.
bool started();

// Load bias of the game's libnative.so, or 0 if it has not been resolved yet.
// The patch layer turns these into absolute addresses with it.
std::uintptr_t nativeBase();

// Dump the last few dozen OpenFile/FileExists calls (path, policy, raw return
// value) to the crash log. Async-signal-safe; called by the crash handler just
// before it re-raises, so a fault that happens just after a file call can be
// tied back to that call.
void dumpRecentFileCalls();

} // namespace nkhook
