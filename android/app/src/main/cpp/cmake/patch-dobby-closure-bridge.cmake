# Patch Dobby's ARM64 closure-bridge template after it is fetched.
#
# Invoked from CMakeLists.txt with -DASM_FILE=<absolute path>; see the
# "Dobby" section there. Safe to run more than once.
#
# Dobby's closure_bridge_arm64.asm addresses the C handler like this:
#
#   adrp TMP_REG_0, cdecl(common_closure_bridge_handler)@PAGE
#   add  TMP_REG_0, TMP_REG_0, cdecl(common_closure_bridge_handler)@PAGEOFF
#   blr  TMP_REG_0
#
# @PAGE / @PAGEOFF are Mach-O relocation suffixes. Clang's ELF path (which is
# what the Android NDK uses) rejects them outright:
#
#   error: invalid symbol kind for ADRP relocation
#   error: invalid fixup for add (uimm12) instruction
#
# A direct `bl` is the equivalent of what the x86-64 bridge does with `call`,
# needs no page arithmetic, and the target is in the same shared object, well
# inside the +/-128 MB CALL26 range.

if(NOT ASM_FILE)
    message(FATAL_ERROR "patch-dobby: ASM_FILE is not set")
endif()
if(NOT EXISTS "${ASM_FILE}")
    message(FATAL_ERROR "patch-dobby: ${ASM_FILE} does not exist")
endif()

file(READ "${ASM_FILE}" dobby_asm)

string(REPLACE
    "adrp TMP_REG_0, cdecl(common_closure_bridge_handler)@PAGE\nadd TMP_REG_0, TMP_REG_0, cdecl(common_closure_bridge_handler)@PAGEOFF\nblr TMP_REG_0"
    "bl cdecl(common_closure_bridge_handler)"
    dobby_asm "${dobby_asm}")

if(dobby_asm MATCHES "@PAGE")
    message(FATAL_ERROR
        "patch-dobby: a @PAGE relocation is still present in ${ASM_FILE}; "
        "the template changed and this patch needs updating")
endif()

file(WRITE "${ASM_FILE}" "${dobby_asm}")
message(STATUS "patch-dobby: replaced the ARM64 @PAGE/@PAGEOFF sequence with a direct bl")
