#include "FlagRegistration.hpp"

#include "../extensions/Extensions.hpp"
#include "../hook.hpp"
#include "../loader.hpp"
#include "../../log.hpp"
#include "../signatures.hpp"
#include "patch_state.hpp"

#include <vector>

namespace nkhook::patches {

namespace {

// The game's nfw::string / nfw::vector are std::string / std::vector with a
// stateless allocator (NKHook5/Util/NewFramework.h), so they are layout- and
// ABI-identical to the standard containers -- both sides use the NDK's libc++.
// Reading the game's strings through std::string is safe; we never write back
// through a game pointer.
using StringLoadCategoryFn = void* (*)(void* self, int category,
                                       const std::string* stringList,
                                       std::size_t stringCount, int indexMode);
using StringLookupFn = std::uint64_t (*)(void* self, int categoryId,
                                         const std::string* textId);

// Dobby writes the trampoline through a plain void*; cast it back at the call
// site. (A pointer to a function pointer cannot be reinterpret_cast to void**
// portably.)
void* g_origLoadCategory = nullptr;
void* g_origLookup = nullptr;

ext::FlagsExtension* flagsFor(const char* name) {
    return dynamic_cast<ext::FlagsExtension*>(
        ext::ExtensionManager::get().GetByName(name));
}

// Registers the vanilla names at their original `1 << index` ids, appends the
// mod's names, and hands the combined list to the original function.
void* loadCategoryHook(void* self, int category, const std::string* stringList,
                       std::size_t stringCount, int indexMode) {
    FlagManager* manager = nullptr;
    const std::vector<std::string>* extra = nullptr;
    std::vector<std::string> empty;

    if (self == g_towerFactory && category == 0) {
        manager = &g_towerFlags;
        if (auto* e = flagsFor("TowerFlags")) extra = &e->GetFlags();
    } else if (self == g_bloonFactory && category == 0) {
        manager = &g_bloonFlags;
        if (auto* e = flagsFor("BloonFlags")) extra = &e->GetFlags();
    } else if (self == g_bloonFactory && category == 1) {
        manager = &g_bloonStatusFlags;
        if (auto* e = flagsFor("StatusFlags")) extra = &e->GetFlags();
    } else if (self == g_weaponFactory && category == 0) {
        manager = &g_weaponFlags;
        if (auto* e = flagsFor("WeaponFlags")) extra = &e->GetFlags();
    }
    if (!extra) extra = &empty;

    auto original = reinterpret_cast<StringLoadCategoryFn>(g_origLoadCategory);
    if (extra->empty()) {
        return original(self, category, stringList, stringCount, indexMode);
    }

    NKH_LOGI("CFlagStringConvertor: injecting %zu custom names", extra->size());

    std::vector<std::string> all;
    all.reserve(stringCount + extra->size());
    for (std::size_t i = 0; i < stringCount; i++) {
        // Vanilla ids are bit flags: 1 << index.
        manager->Register(static_cast<std::uint64_t>(1) << i, stringList[i]);
        all.push_back(stringList[i]);
    }
    for (const auto& flag : *extra) {
        std::uint64_t id = manager->Register(flag);
        NKH_LOGI("  injected '%s' at slot 0x%llx", flag.c_str(),
                 static_cast<unsigned long long>(id));
        all.push_back(flag);
    }

    return original(self, category, all.data(), all.size(), indexMode);
}

std::uint64_t lookupHook(void* self, int categoryId, const std::string* textId) {
    auto original = reinterpret_cast<StringLookupFn>(g_origLookup);
    std::uint64_t result = textId ? original(self, categoryId, textId) : 0;
    if (result != 0 || !textId) return result;

    // Only reach for the mod table when the game did not know the name: it
    // returns 0 for an unknown one and silently drops the flag. Overriding a
    // non-zero result would shadow every vanilla type with "INVALID".
    if (self == g_towerFactory && categoryId == 0)
        return g_towerFlags.GetFlag(*textId);
    if (self == g_bloonFactory) {
        if (categoryId == 0) return g_bloonFlags.GetFlag(*textId);
        if (categoryId == 1) return g_bloonStatusFlags.GetFlag(*textId);
    }
    if (self == g_weaponFactory && categoryId == 0)
        return g_weaponFlags.GetFlag(*textId);
    return result;
}

bool applyPatch(std::uintptr_t rva, const char* name, void* hook,
                void** original) {
    std::uintptr_t base = nativeBase();
    if (base == 0) {
        NKH_LOGW("%s: libnative base not resolved, skipping", name);
        return false;
    }
    if (rva == 0) {
        NKH_LOGW("%s: no Android address yet, skipping", name);
        return false;
    }
    return nkhook::hookRva(base, rva, hook, original);
}

} // namespace

bool FlagLoadCategory::Apply() {
    return applyPatch(sig::activeGame().flagRegisterCategory,
                      GetName().c_str(),
                      reinterpret_cast<void*>(&loadCategoryHook),
                      &g_origLoadCategory);
}

bool FlagStringToFlag::Apply() {
    return applyPatch(sig::activeGame().flagLookup, GetName().c_str(),
                      reinterpret_cast<void*>(&lookupHook), &g_origLookup);
}

} // namespace nkhook::patches
