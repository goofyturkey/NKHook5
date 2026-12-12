#include "LicenseSpoof.hpp"

#include "../hook.hpp"
#include "../loader.hpp"
#include "../signatures.hpp"
#include "../../log.hpp"

#include <sys/mman.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>

namespace nkhook::patches {

namespace {

// CGoogleLicensing layout (read out of the v7a nativeLicenseResult 0x51b89c,
// which does `strd state, reason, [this + 4]`):
//   +0x04  int  state   1 = licensed, 2 = denied, 3 = checking, 0 = error
//   +0x08  int  reason
constexpr std::int32_t kStateLicensed = 1;
constexpr std::uintptr_t kStateOffset = 0x04;
constexpr std::uintptr_t kReasonOffset = 0x08;

void forceLicensed(void* self) {
    if (self == nullptr) return;
    // Plain stores: the object is the engine's own, already constructed.
    auto* state = reinterpret_cast<volatile std::int32_t*>(
        reinterpret_cast<char*>(self) + kStateOffset);
    auto* reason = reinterpret_cast<volatile std::int32_t*>(
        reinterpret_cast<char*>(self) + kReasonOffset);
    *state = kStateLicensed;
    *reason = 0;
}

// Replaces CGoogleLicensing::StartLicenseCheck(const std::string &). The
// original sets state = 3 (checking) and calls the Java check; answering
// directly keeps the whole round-trip out of the game.
void startLicenseCheck(void* self, const void* /*payload*/) {
    NKH_LOGI("license: StartLicenseCheck answered 'licensed' natively");
    forceLicensed(self);
}

void* g_origInit = nullptr;

// CGoogleLicensing::Init still runs so nativeLicenseResult stays registered,
// then the state is forced.
void initHook(void* self) {
    if (g_origInit != nullptr) {
        reinterpret_cast<void (*)(void*)>(g_origInit)(self);
    }
    NKH_LOGI("license: Init ran; state forced to 'licensed'");
    forceLicensed(self);
}

// Overwrite code in libnative. Dobby already makes the text writable for its
// own hooks; this is the raw 2-byte patch the licence gate needs.
bool writeCode(std::uintptr_t address, const void* bytes, std::size_t len) {
    std::uintptr_t page = address & ~static_cast<std::uintptr_t>(0xFFF);
    if (mprotect(reinterpret_cast<void*>(page), 0x1000,
                 PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        NKH_LOGW("license: mprotect failed at %p", reinterpret_cast<void*>(address));
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(address), bytes, len);
    __builtin___clear_cache(reinterpret_cast<char*>(address),
                            reinterpret_cast<char*>(address) + len);
    return true;
}

} // namespace

bool LicenseSpoof::Apply() {
    std::uintptr_t base = nativeBase();
    if (base == 0) {
        NKH_LOGW("%s: libnative base not resolved, skipping", GetName().c_str());
        return false;
    }

    bool any = false;

    // 1. The check itself: answer "licensed" without entering Java.
    if (hookRva(base, sig::CGoogleLicensing_StartLicenseCheck,
                reinterpret_cast<void*>(&startLicenseCheck), nullptr)) {
        any = true;
    } else {
        NKH_LOGW("license: could not hook StartLicenseCheck");
    }

    // 2. Init: keep the RegisterNatives call, then force the state.
    if (hookRva(base, sig::CGoogleLicensing_Init,
                reinterpret_cast<void*>(&initHook),
                reinterpret_cast<void**>(&g_origInit))) {
        any = true;
    } else {
        NKH_LOGW("license: could not hook Init");
    }

    // 3. The main menu's failure branch. v7a only: the gate is
    //    `cbnz r0, #0x4d24e6` at 0x4d2486 (2 bytes). A 2-byte `b.n` to the
    //    same target makes the LicenseScreen path unreachable.
    if (sig::CMainMenuScreen_Phone_LicenseGate != 0) {
        // b.n #+0x5c  (offset 0x4d24e6 - (0x4d2486 + 4) = 0x5c, imm8 = 0x2e)
        const std::uint16_t branch = 0xE02E;
        if (writeCode(base + sig::CMainMenuScreen_Phone_LicenseGate,
                      &branch, sizeof(branch))) {
            NKH_LOGI("license: CMainMenuScreen_Phone licence gate bypassed "
                     "(libnative+0x%lx)",
                     (unsigned long)sig::CMainMenuScreen_Phone_LicenseGate);
            any = true;
        }
    } else {
        NKH_LOGW("license: no CMainMenuScreen_Phone licence-gate address for "
                 "this ABI; the LicenseScreen bypass was NOT applied");
    }

    return any;
}

} // namespace nkhook::patches
