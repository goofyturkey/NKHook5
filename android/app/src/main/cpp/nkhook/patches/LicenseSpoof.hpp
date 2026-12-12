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
//   * On armeabi-v7a the CMainMenuScreen_Phone::Process licence-failure branch
//     is made unreachable; the arm64 offset is unknown, so that half is
//     reported rather than guessed.
//
// The state machine lives at [this + 4] (1 = licensed, 2 = denied, 3 = checking,
// 0 = error) with the reason at [this + 8] -- read out of the v7a
// nativeLicenseResult (0x51b89c) and the v7a accessors 0x51bcf5 / 0x51bcf9.

#include "IPatch.hpp"

namespace nkhook::patches {

class LicenseSpoof : public IPatch {
public:
    LicenseSpoof() : IPatch("CGoogleLicensing") {}
    bool Apply() override;
};

} // namespace nkhook::patches
