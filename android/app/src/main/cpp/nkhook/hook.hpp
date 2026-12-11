#pragma once
// hook.hpp -- thin wrapper over Dobby (inline hooking).
//
// PolyHook2/Zydis in the Windows loader only understands x86. Dobby is the
// closest drop-in: it overwrites the target prologue and gives back a
// trampoline for the original. Only the 64-bit build links the real Dobby --
// on armeabi-v7a this resolves to the stub in cpp/dobby_armv7/, which always
// refuses, and start() never calls it anyway (see signatures.hpp).

#include <cstdint>

namespace nkhook {

// Install an inline hook. `address` is an absolute address; `replacement` is
// called instead; `original` receives a trampoline callable with the original
// signature. Returns false on failure.
bool hook(std::uintptr_t address, void* replacement, void** original);

// Convenience: hook an RVA inside libnative.so.
bool hookRva(std::uintptr_t base, std::uintptr_t rva, void* replacement, void** original);

} // namespace nkhook
