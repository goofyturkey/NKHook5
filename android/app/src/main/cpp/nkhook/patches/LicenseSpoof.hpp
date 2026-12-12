#pragma once
// LicenseSpoof.hpp -- answer the game's licence check with "licensed".
//
// The rehost runs a from-scratch Java shell, so none of Ninja Kiwi's licence
// backend exists: no Google Play licensing service, no store receipt. The
// engine's CGoogleLicensing asks com/ninjakiwi/LicenseChecker.check(payload)
// and records the answer; the Java stub in this launcher already answers
// `nativeLicenseResult(0, 0)` (the LVL "licensed" state). This patch is the
// native side of the same answer, so the check passes even if the Java
// round-trip is ever skipped or its result is overridden:
//
//   * CGoogleLicensing::StartLicenseCheck is replaced outright -- it is the
//     only thing that starts the check, so nothing reaches Java.
//   * CGoogleLicensing::Init still runs (it registers nativeLicenseResult) but
//     the state is forced afterwards.
//   * The CMainMenuScreen_Phone::Process licence-failure branch is made
//     unreachable on both ABIs (the guard branch is rewritten as an
//     unconditional branch to its own target).
//
// The state machine lives at [this + 4] / [this + 8] (v7a / arm64) with the
// reason 4 bytes later -- 1 = licensed, 2 = denied, 3 = checking, 0 = error.
// Read out of nativeLicenseResult (v7a 0x51b89c `strd [this+4]`, arm64 0x7a50f8
// `stp [this+8]`) and the accessors 0x51bcf5 / 0x51bcf9 / 0x51bd03 (v7a) and
// 0x7a56d4 / 0x7a56dc / 0x7a56ec (arm64).

#include "IPatch.hpp"

namespace nkhook::patches {

class LicenseSpoof : public IPatch {
public:
    LicenseSpoof() : IPatch("CGoogleLicensing") {}
    bool Apply() override;
};

} // namespace nkhook::patches
