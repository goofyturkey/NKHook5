#include "FactorySingletons.hpp"

#include "../hook.hpp"
#include "../loader.hpp"
#include "../../log.hpp"
#include "../signatures.hpp"
#include "patch_state.hpp"

namespace nkhook::patches {

namespace {

// A factory constructor returns `this`. The receiver is spilled to the stack
// before anything else happens, because the original's remaining arguments are
// still live in x1..x7 on entry and any other call would clobber them. The
// trampoline is called first, while those registers are intact.
using CtorFn = void* (*)(void*);

// Dobby writes each trampoline through a plain void*; cast back at the call
// site.
void* g_origBloonFactory = nullptr;
void* g_origTowerFactory = nullptr;
void* g_origWeaponFactory = nullptr;

void* bloonFactoryCtor(void* self) {
    void* me = self;
    void* result = reinterpret_cast<CtorFn>(g_origBloonFactory)(me);
    g_bloonFactory = me;
    return result;
}

void* towerFactoryCtor(void* self) {
    void* me = self;
    void* result = reinterpret_cast<CtorFn>(g_origTowerFactory)(me);
    g_towerFactory = me;
    return result;
}

void* weaponFactoryCtor(void* self) {
    void* me = self;
    void* result = reinterpret_cast<CtorFn>(g_origWeaponFactory)(me);
    g_weaponFactory = me;
    return result;
}

template <std::uintptr_t kRva, void*& kOriginal>
bool applyFactoryCtor(void* hook, const char* name) {
    std::uintptr_t base = nativeBase();
    if (base == 0) {
        NKH_LOGW("%s: libnative base not resolved, skipping", name);
        return false;
    }
    if (kRva == 0) {
        NKH_LOGW("%s: no Android address yet, skipping", name);
        return false;
    }
    return nkhook::hookRva(base, kRva, hook, &kOriginal);
}

} // namespace

bool BloonFactoryConstructor::Apply() {
    return applyFactoryCtor<sig::CBloonFactory_CCTOR, g_origBloonFactory>(
        reinterpret_cast<void*>(&bloonFactoryCtor), GetName().c_str());
}

bool TowerFactoryConstructor::Apply() {
    return applyFactoryCtor<sig::CTowerFactory_CCTOR, g_origTowerFactory>(
        reinterpret_cast<void*>(&towerFactoryCtor), GetName().c_str());
}

bool WeaponFactoryConstructor::Apply() {
    return applyFactoryCtor<sig::CWeaponFactory_CCTOR, g_origWeaponFactory>(
        reinterpret_cast<void*>(&weaponFactoryCtor), GetName().c_str());
}

} // namespace nkhook::patches
