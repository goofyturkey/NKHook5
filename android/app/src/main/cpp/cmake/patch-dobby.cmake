# Patches for Dobby, applied to the source tree CMakeLists.txt fetches.
#
# Invoked as:  cmake -DDOBBY_SOURCE_DIR=<dir> -P patch-dobby.cmake
#
# Dobby's master branch does not build against a current Android NDK / LLVM
# out of the box. Four independent problems, all worked around here. Every
# replacement is verified, and the script fails the configure if a template no
# longer matches, so a Dobby update cannot silently reintroduce a breakage.
#
# 1. closure_bridge_arm64.asm uses Mach-O @PAGE/@PAGEOFF relocations, which
#    clang's ELF path rejects ("invalid symbol kind for ADRP relocation").
# 2. os_arch_features.h calls OSMemory::SetPermission, but platform.h (which
#    declares OSMemory) is in an include cycle with this header, so the
#    declaration is not reliably visible.
# 3. Linux/ProcessRuntime.cc takes the address of MemRange::start instead of
#    calling it.
# 4. RuntimeModule has no load_address member; the field is called base.
# 5. code-patch-tool-posix.cc includes core/arch/Cpu.h, which does not exist
#    anywhere in Dobby (it was folded into CpuRegister.h) and is not needed.
#    registers-arm.h makes the same mistake, and that one IS compiled -- but
#    only for a 32-bit build, so it went unnoticed until armeabi-v7a was added.

if(NOT DOBBY_SOURCE_DIR)
    message(FATAL_ERROR "patch-dobby: DOBBY_SOURCE_DIR is not set")
endif()

# nkhook_patch(<file> <old> <new> <label>)
function(nkhook_patch file old new label)
    if(NOT EXISTS "${file}")
        message(FATAL_ERROR "patch-dobby: ${file} does not exist")
    endif()
    file(READ "${file}" content)
    string(FIND "${content}" "${old}" pos)
    if(pos EQUAL -1)
        # Not there: either it is already patched, or the file changed shape.
        string(FIND "${content}" "${new}" new_pos)
        if(NOT new_pos EQUAL -1)
            message(STATUS "patch-dobby: ${label} already applied (${file})")
            return()
        endif()
        message(FATAL_ERROR "patch-dobby: could not find the ${label} text in ${file}")
    endif()
    string(REPLACE "${old}" "${new}" content "${content}")
    file(WRITE "${file}" "${content}")
    message(STATUS "patch-dobby: ${label} (${file})")
endfunction()

set(ASM "${DOBBY_SOURCE_DIR}/source/TrampolineBridge/ClosureTrampolineBridge/arm64/closure_bridge_arm64.asm")
set(ARCH "${DOBBY_SOURCE_DIR}/common/os_arch_features.h")
set(LINUX_RT "${DOBBY_SOURCE_DIR}/source/Backend/UserMode/PlatformUtil/Linux/ProcessRuntime.cc")
set(ELF_RESOLVER "${DOBBY_SOURCE_DIR}/builtin-plugin/SymbolResolver/elf/dobby_symbol_resolver.cc")

#--- 1. ARM64 closure bridge ----------------------------------------------
nkhook_patch("${ASM}"
    "adrp TMP_REG_0, cdecl(common_closure_bridge_handler)@PAGE\nadd TMP_REG_0, TMP_REG_0, cdecl(common_closure_bridge_handler)@PAGEOFF\nblr TMP_REG_0"
    "bl cdecl(common_closure_bridge_handler)"
    "closure-bridge @PAGE/@PAGEOFF")
file(READ "${ASM}" asm_after)
if(asm_after MATCHES "@PAGE")
    message(FATAL_ERROR "patch-dobby: a @PAGE relocation is still present in ${ASM}")
endif()

#--- 2. make_memory_readable ----------------------------------------------
nkhook_patch("${ARCH}"
    "#include <sys/types.h>\n#include <stddef.h>\n#include \"pac_kit.h\"\n"
    "#include <sys/types.h>\n#include <stddef.h>\n#include <sys/mman.h>\n#include <unistd.h>\n#include <cstdint>\n#include \"pac_kit.h\"\n"
    "os_arch_features includes")
nkhook_patch("${ARCH}"
    "#if defined(ANDROID)\n  auto page = (void *)ALIGN_FLOOR(address, OSMemory::PageSize());\n  if (!OSMemory::SetPermission(page, OSMemory::PageSize(), kReadExecute)) {\n    return;\n  }\n#endif"
    "#if defined(ANDROID)\n  // OSMemory lives in PlatformUnifiedInterface/platform.h, which is part of\n  // an include cycle with this header (platform.h -> dobby/common.h ->\n  // os_arch_features.h), so the declaration is not reliably visible here.\n  // Call mprotect directly instead.\n  (void)size;\n  const uintptr_t page_size = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));\n  void *page = reinterpret_cast<void *>(reinterpret_cast<uintptr_t>(address) &\n                                            ~(page_size - 1));\n  if (mprotect(page, page_size, PROT_READ | PROT_EXEC) != 0) {\n    return;\n  }\n#endif"
    "make_memory_readable")
file(READ "${ARCH}" arch_after)
if(arch_after MATCHES "OSMemory::")
    message(FATAL_ERROR "patch-dobby: ${ARCH} still calls into OSMemory")
endif()

#--- 3. MemRange::start is a method ---------------------------------------
nkhook_patch("${LINUX_RT}"
    "return (a.start < b.start);"
    "return (a.start() < b.start());"
    "MemRange::start call")

#--- 4. RuntimeModule::load_address -> base -------------------------------
nkhook_patch("${LINUX_RT}" ".load_address" ".base" "load_address -> base")
nkhook_patch("${ELF_RESOLVER}" ".load_address" ".base" "load_address -> base")

#--- 5. stale include of a header Dobby no longer ships -------------------
set(CODE_PATCH_TOOL "${DOBBY_SOURCE_DIR}/source/Backend/UserMode/ExecMemory/code-patch-tool-posix.cc")
nkhook_patch("${CODE_PATCH_TOOL}" "#include \"core/arch/Cpu.h\"\n" "" "stale core/arch/Cpu.h include")

#--- 6. ARM32 registers include the same nonexistent header -----------------
# arm64's registers-arm64.h includes core/arch/CpuRegister.h; the ARM header
# still names the old Cpu.h, so a 32-bit build fails before compiling anything.
set(ARM_REGISTERS "${DOBBY_SOURCE_DIR}/source/core/arch/arm/registers-arm.h")
nkhook_patch("${ARM_REGISTERS}"
    "#include \"core/arch/Cpu.h\""
    "#include \"core/arch/CpuRegister.h\""
    "ARM32 registers Cpu.h -> CpuRegister.h")
file(READ "${ARM_REGISTERS}" arm_registers_after)
if(arm_registers_after MATCHES "core/arch/Cpu\\.h")
    message(FATAL_ERROR "patch-dobby: ${ARM_REGISTERS} still includes core/arch/Cpu.h")
endif()
