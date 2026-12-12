#include "PatchManager.hpp"

#include "../../log.hpp"

#include "FactorySingletons.hpp"
#include "FlagRegistration.hpp"
#include "LicenseSpoof.hpp"

namespace nkhook::patches {

std::vector<IPatch*>& PatchManager::patches() {
    static std::vector<IPatch*> instance;
    return instance;
}

const std::vector<IPatch*>& PatchManager::GetPatches() { return patches(); }

void PatchManager::ApplyPatch(IPatch* toAdd) {
    if (toAdd->Apply()) {
        patches().push_back(toAdd);
        NKH_LOGI("Successfully applied '%s' patch", toAdd->GetName().c_str());
    } else {
        NKH_LOGW("Failed to apply patch: %s", toAdd->GetName().c_str());
    }
}

void PatchManager::ApplyAll() {
    // Order mirrors NKHook5/Patches/PatchManager.cpp. The factory constructors
    // come first: the flag patches compare `this` against the singletons they
    // capture, so those pointers have to be recorded before any name table is
    // registered.
    ApplyPatch(new BloonFactoryConstructor());
    ApplyPatch(new TowerFactoryConstructor());
    ApplyPatch(new WeaponFactoryConstructor());

    ApplyPatch(new FlagLoadCategory());
    ApplyPatch(new FlagStringToFlag());

    // Licensing is independent of the factories, so it goes last.
    ApplyPatch(new LicenseSpoof());

    NKH_LOGI("patch layer: %zu of the ported patches applied",
             patches().size());
}

} // namespace nkhook::patches
