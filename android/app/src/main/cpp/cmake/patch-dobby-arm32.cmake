# Patches for the pre-refactor Dobby that the armeabi-v7a build pins.
#
# Invoked as:  cmake -DDOBBY_SOURCE_DIR=<dir> -P patch-dobby-arm32.cmake
#
# external/logging/logging/logging.h defines `Logger::Shared()` in the header
# without marking it inline:
#
#     inline static Logger gLogger;
#     Logger *Logger::Shared() {
#       return &gLogger;
#     }
#
# Every Dobby source that includes the header therefore emits a strong
# definition of `Logger::Shared()`. A static archive tolerates that, but linking
# libnkhook.so pulls several of those objects in and the link dies with
# "duplicate symbol: Logger::Shared()". Marking the function inline lets the
# definitions merge; `gLogger` is already an inline variable.
#
# This is the only source change the ARM32 pin needs. Dobby's own SHARED target
# still fails to link for ARM32 and is kept out of `all` by CMakeLists.txt --
# libnkhook.so links dobby_static, which is all that is required.
#
# As with patch-dobby.cmake, every replacement is verified: the script fails the
# configure if the template no longer matches, so a Dobby update cannot
# silently reintroduce the breakage.

if(NOT DOBBY_SOURCE_DIR)
    message(FATAL_ERROR "patch-dobby-arm32: DOBBY_SOURCE_DIR is not set")
endif()

# nkhook_patch(<file> <old> <new> <label>)
function(nkhook_patch file old new label)
    if(NOT EXISTS "${file}")
        message(FATAL_ERROR "patch-dobby-arm32: ${file} does not exist")
    endif()
    file(READ "${file}" content)
    string(FIND "${content}" "${old}" pos)
    if(pos EQUAL -1)
        string(FIND "${content}" "${new}" new_pos)
        if(NOT new_pos EQUAL -1)
            message(STATUS "patch-dobby-arm32: ${label} already applied (${file})")
            return()
        endif()
        message(FATAL_ERROR "patch-dobby-arm32: could not find the ${label} text in ${file}")
    endif()
    string(REPLACE "${old}" "${new}" content "${content}")
    file(WRITE "${file}" "${content}")
    message(STATUS "patch-dobby-arm32: ${label} (${file})")
endfunction()

set(LOGGING "${DOBBY_SOURCE_DIR}/external/logging/logging/logging.h")

nkhook_patch("${LOGGING}"
    "Logger *Logger::Shared() {"
    "inline Logger *Logger::Shared() {"
    "Logger::Shared inline")

# InterceptEntry's constructor leaves relocated_addr / relocated_size /
# patched_size / origin_insn_size / thumb_mode uninitialised. DobbyHook ignores
# the result of GenerateRelocatedCode(), so if instruction relocation ever fails
# the entry keeps an uninitialised relocated_addr and DobbyHook still returns 0;
# the caller then calls through garbage. Zero them so the failure is observable
# as a null trampoline instead of a jump into random memory.
set(ENTRY "${DOBBY_SOURCE_DIR}/source/InterceptEntry.cpp")

nkhook_patch("${ENTRY}"
    "InterceptEntry::InterceptEntry(InterceptEntryType type, addr_t address) {\n  this->type = type;\n"
    "InterceptEntry::InterceptEntry(InterceptEntryType type, addr_t address) {\n  this->type = type;\n  this->relocated_addr = 0;\n  this->relocated_size = 0;\n  this->patched_size = 0;\n  this->origin_insn_size = 0;\n  this->thumb_mode = false;\n"
    "InterceptEntry initialisation")

file(READ "${ENTRY}" entry_after)
string(FIND "${entry_after}" "this->relocated_addr = 0;" entry_pos)
if(entry_pos EQUAL -1)
    message(FATAL_ERROR
            "patch-dobby-arm32: ${ENTRY} does not initialise relocated_addr")
endif()

file(READ "${LOGGING}" logging_after)
string(FIND "${logging_after}" "inline Logger *Logger::Shared()" logging_pos)
if(logging_pos EQUAL -1)
    message(FATAL_ERROR
            "patch-dobby-arm32: ${LOGGING} still defines Logger::Shared() without inline")
endif()
