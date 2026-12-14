#include "FactorySingletons.hpp"

#include "../hook.hpp"
#include "../loader.hpp"
#include "../../log.hpp"
#include "../signatures.hpp"
#include "patch_state.hpp"

namespace nkhook::patches {

namespace {

// A factory constructor returns `this`. Its argument count is not recorded
// anywhere -- the v7a tower and weapon constructors read a second pointer
// argument, and the arm64 ones may pass more -- so every hook forwards all
// four argument registers (r0-r3 / x0-x3) to the trampoline. Arguments the
// original takes on the stack are untouched, because the hook has a normal
// stack frame of its own.
using CtorFn = void* (*)(void*, void*, void*, void*);

// Dobby writes each trampoline through a plain void*; cast back at the call
// site.
void* g_origBloonFactory = nullptr;
void* g_origTowerFactory = nullptr;
void* g_origWeaponFactory = nullptr;

void* bloonFactoryCtor(void* self, void* a1, void* a2, void* a3) {
    void* me = self;
    void* result = reinterpret_cast<CtorFn>(g_origBloonFactory)(me, a1, a2, a3);
    g_bloonFactory = me;
    return result;
}

void* towerFactoryCtor(void* self, void* a1, void* a2, void* a3) {
    void* me = self;
    void* result = reinterpret_cast<CtorFn>(g_origTowerFactory)(me, a1, a2, a3);
    g_towerFactory = me;
    return result;
}

void* weaponFactoryCtor(void* self, void* a1, void* a2, void* a3) {
    void* me = self;
    void* result = reinterpret_cast<CtorFn>(g_origWeaponFactory)(me, a1, a2, a3);
    g_weaponFactory = me;
    return result;
}

bool applyFactoryCtor(std::uintptr_t rva, void* hook, void*& original,
                      const char* name) {
    std::uintptr_t base = nativeBase();
    if (base == 0) {
        NKH_LOGW("%s: libnative base not resolved, skipping", name);
        return false;
    }
    if (rva == 0) {
        NKH_LOGW("%s: no Android address yet, skipping", name);
        return false;
    }
    return nkhook::hookRva(base, rva, hook, &original);
}

} // namespace

bool BloonFactoryConstructor::Apply() {
    return applyFactoryCtor(sig::activeGame().bloonFactoryCctor,
                            reinterpret_cast<void*>(&bloonFactoryCtor),
                            g_origBloonFactory, GetName().c_str());
}

bool TowerFactoryConstructor::Apply() {
    return applyFactoryCtor(sig::activeGame().towerFactoryCctor,
                            reinterpret_cast<void*>(&towerFactoryCtor),
                            g_origTowerFactory, GetName().c_str());
}

bool WeaponFactoryConstructor::Apply() {
    return applyFactoryCtor(sig::activeGame().weaponFactoryCctor,
                            reinterpret_cast<void*>(&weaponFactoryCtor),
                            g_origWeaponFactory, GetName().c_str());
}

} // namespace nkhook::patches
