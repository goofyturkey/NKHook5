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

// CGoogleLicensing layout. The two ABIs pack the fields differently:
//   armeabi-v7a  nativeLicenseResult 0x51b89c does `strd state, reason, [this+4]`
//                -> state +0x04, reason +0x08
//   arm64        nativeLicenseResult 0x7a50f8 does `stp state, reason, [this+8]`
//                -> state +0x08, reason +0x0c
// state: 1 = licensed, 2 = denied, 3 = checking, 0 = error.
constexpr std::int32_t kStateLicensed = 1;
#if NKH_ARCH_AARCH64
constexpr std::uintptr_t kStateOffset = 0x08;
constexpr std::uintptr_t kReasonOffset = 0x0c;
#else
constexpr std::uintptr_t kStateOffset = 0x04;
constexpr std::uintptr_t kReasonOffset = 0x08;
#endif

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

    const sig::GameSig& game = sig::activeGame();

    // 1. The check itself: answer "licensed" without entering Java.
    if (game.licensingStartLicenseCheck != 0 &&
        hookRva(base, game.licensingStartLicenseCheck,
                reinterpret_cast<void*>(&startLicenseCheck), nullptr)) {
        any = true;
    } else {
        NKH_LOGW("license: could not hook StartLicenseCheck");
    }

    // 2. Init: keep the RegisterNatives call, then force the state.
    if (game.licensingInit != 0 &&
        hookRva(base, game.licensingInit,
                reinterpret_cast<void*>(&initHook),
                reinterpret_cast<void**>(&g_origInit))) {
        any = true;
    } else {
        NKH_LOGW("license: could not hook Init");
    }

    // 3. The main menu's failure branch. The gate is the conditional branch
    //    that skips the failure block (the block that logs "App has failed
    //    license check" and pushes LicenseScreen). Rewriting it as an
    //    unconditional branch to the same target makes that block unreachable.
    //    v7a: 2-byte `cbnz` -> 2-byte `b.n`; arm64: 4-byte `tbnz` -> 4-byte `b`.
    if (game.licenseGate != 0) {
        std::uintptr_t gate = base + game.licenseGate;
        std::uintptr_t target = base + game.licenseGateTarget;
        bool written = false;
#if NKH_ARCH_AARCH64
        std::int64_t off = static_cast<std::int64_t>(target - gate);
        if (off >= -(1ll << 27) && off < (1ll << 27) && (off & 3) == 0) {
            const std::uint32_t branch =
                0x14000000u | (static_cast<std::uint32_t>(off >> 2) & 0x03FFFFFFu);
            written = writeCode(gate, &branch, sizeof(branch));
        }
#else
        std::int64_t off = static_cast<std::int64_t>(target - gate) - 4;
        if (off >= -(1ll << 10) && off < (1ll << 10) && (off & 1) == 0) {
            const std::uint16_t branch =
                static_cast<std::uint16_t>(0xE000u | ((off >> 1) & 0x7FF));
            written = writeCode(gate, &branch, sizeof(branch));
        }
#endif
        if (written) {
            NKH_LOGI("license: CMainMenuScreen_Phone licence gate bypassed "
                     "(libnative+0x%lx -> libnative+0x%lx)",
                     (unsigned long)game.licenseGate,
                     (unsigned long)game.licenseGateTarget);
            any = true;
        } else {
            NKH_LOGW("license: could not rewrite the CMainMenuScreen_Phone "
                     "licence gate");
        }
    } else {
        NKH_LOGW("license: no CMainMenuScreen_Phone licence-gate address for "
                 "this ABI; the LicenseScreen bypass was NOT applied");
    }

    return any;
}

} // namespace nkhook::patches
