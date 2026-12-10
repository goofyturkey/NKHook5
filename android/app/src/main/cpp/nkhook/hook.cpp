#include "hook.hpp"

#include <dobby.h>

#include "../log.hpp"

namespace nkhook {

bool hook(std::uintptr_t address, void* replacement, void** original) {
    if (address == 0 || replacement == nullptr) {
        NKH_LOGE("hook: bad arguments (addr=%p)", (void*)address);
        return false;
    }
    int r = DobbyHook(reinterpret_cast<void*>(address), replacement, original);
    if (r != 0) {
        NKH_LOGE("DobbyHook failed at %p (code %d)", (void*)address, r);
        return false;
    }
    NKH_LOGD("hooked %p -> %p (trampoline %p)", (void*)address, replacement,
             original ? *original : nullptr);
    return true;
}

bool hookRva(std::uintptr_t base, std::uintptr_t rva, void* replacement, void** original) {
    return hook(base + rva, replacement, original);
}

} // namespace nkhook
