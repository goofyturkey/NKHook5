#pragma once
// patch_state.hpp -- the singletons the factory patches capture.
//
// Windows has the same globals, defined in the patch translation units and
// shared through extern declarations (Patches/{CBloonFactory,CTowerFactory,
// CWeaponFactory}/*.cpp, Util/FlagManager.h). They live here so the Android
// port has exactly one definition.

#include <cstdint>

#include "../util/FlagManager.hpp"

namespace nkhook::patches {

// Set by the factory constructor hooks. The CFlagStringConvertor hooks
// compare `this` against them to decide which name table is being touched.
inline void* g_bloonFactory = nullptr;
inline void* g_towerFactory = nullptr;
inline void* g_weaponFactory = nullptr;

// One flag namespace per factory category, mirroring upstream.
inline FlagManager g_bloonFlags;
inline FlagManager g_bloonStatusFlags;
inline FlagManager g_towerFlags;
inline FlagManager g_weaponFlags;

} // namespace nkhook::patches
