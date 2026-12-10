#pragma once
// IPatch.hpp -- the Android counterpart of NKHook5/Patches/IPatch.h.
//
// PolyHook2/Zydis only disassemble x86, so the Windows IPatch could not be
// reused. This version is deliberately tiny: a name for logging and an Apply()
// that installs the hook. The hook itself lives in nkhook/hook.hpp (Dobby).

#include <string>

namespace nkhook::patches {

class IPatch {
public:
    explicit IPatch(std::string name) : name_(std::move(name)) {}
    virtual ~IPatch() = default;

    const std::string& GetName() const { return name_; }

    // Install the hook. Return false if the target could not be resolved or
    // Dobby refused it; a false return is logged, never fatal.
    virtual bool Apply() = 0;

private:
    std::string name_;
};

} // namespace nkhook::patches
