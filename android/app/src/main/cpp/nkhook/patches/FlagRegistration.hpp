#pragma once
// FlagRegistration.hpp -- the CFlagStringConvertor patches.
//
// Windows: Patches/CFlagStringConvertor/{LoadCategory,FlagToString,StringToFlag}.cpp
//
// Every factory (bloon / tower / weapon) derives from CFlagStringConvertor and
// uses it to turn JSON names into 64-bit flags. The Windows loader hijacks the
// three entry points to inject the names a mod registered through its
// Flags.json, so a mod can add new tower / bloon / weapon / status types.
//
// Addresses come from btd5-Decomp's flag-tables.md:
//   RegisterCategory 0x37c92c   (Windows "LoadCategory")
//   Lookup           0x379d78   (Windows "StringToFlag")
// The Windows "FlagToString" (flag -> name) has no labelled counterpart yet.

#include "IPatch.hpp"

namespace nkhook::patches {

class FlagLoadCategory : public IPatch {
public:
    FlagLoadCategory() : IPatch("CFlagStringConvertor::LoadCategory") {}
    bool Apply() override;
};

class FlagStringToFlag : public IPatch {
public:
    FlagStringToFlag() : IPatch("CFlagStringConvertor::StringToFlag") {}
    bool Apply() override;
};

} // namespace nkhook::patches
