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
    std::uintptr_t address = base + rva;
#if defined(__arm__) && !defined(__aarch64__)
    // ARM32 code is Thumb-2. Dobby decides Thumb vs ARM from bit 0 of the
    // address it is handed: an even address makes it relocate the prologue as
    // ARM instructions and plant an ARM branch, which faults as soon as the
    // game calls the hooked function. The real code address is the RVA; the
    // low bit is only a mode flag, and Dobby strips it back out.
    address |= 1;
#endif
    return hook(address, replacement, original);
}

} // namespace nkhook
