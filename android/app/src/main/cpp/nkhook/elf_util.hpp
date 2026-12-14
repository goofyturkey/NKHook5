#pragma once
// elf_util.hpp -- locate libnative.so in our own process and turn RVAs into
// pointers. The Geode-style launcher loads the game's unmodified native library
// into the launcher process, so the library is visible through the normal
// program-header iterator.

#include <cstdint>
#include <string>
#include <vector>

#include "signatures.hpp"

namespace nkhook {

struct ModuleInfo {
    std::uintptr_t base = 0;   // load bias (dlpi_addr)
    std::uintptr_t size = 0;   // PT_LOAD span
    std::string name;          // soname / path
    std::string path;
};

// Walk dl_iterate_phdr and return every loaded module.
std::vector<ModuleInfo> enumerateModules();

// Find the BTD5 native library. Matches the soname "libnative.so" but NOT our
// own hook module. Returns false if absent.
bool findLibNative(ModuleInfo& out);

// Read the build ID (.note.android.ident / NT_GNU_BUILD_ID) for the guard.
std::string readBuildId(const ModuleInfo& mod);

// True when the module looks like the reference binary of `game`.
bool verifyLibNative(const ModuleInfo& mod, const sig::GameSig& game);

// base + rva
inline std::uintptr_t rva(const ModuleInfo& mod, std::uintptr_t offset) {
    return mod.base + offset;
}

// Search the module's executable segment for an ADRP+ADD pair that materialises
// target = base + rva. Returns the address of the instruction pair, or 0.
std::uintptr_t findVtableReference(const ModuleInfo& mod, std::uintptr_t vtableRva);

} // namespace nkhook
