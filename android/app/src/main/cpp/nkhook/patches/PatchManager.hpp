#pragma once
// PatchManager.hpp -- Android counterpart of NKHook5/Patches/PatchManager.h.
//
// Windows applies 31 patches in a fixed order. The Android port does the same,
// minus the ones that only exist to undo Windows runtime behaviour, and with
// each target's RVA coming from signatures.hpp. A patch whose RVA is still 0
// is skipped with a log line rather than guessed at.

#include <vector>

#include "IPatch.hpp"

namespace nkhook::patches {

class PatchManager {
public:
    // Install every ported patch. Safe to call once.
    static void ApplyAll();

    // Apply a single patch; logs the outcome the way upstream does.
    static void ApplyPatch(IPatch* toAdd);

    static const std::vector<IPatch*>& GetPatches();

private:
    static std::vector<IPatch*>& patches();
};

} // namespace nkhook::patches
