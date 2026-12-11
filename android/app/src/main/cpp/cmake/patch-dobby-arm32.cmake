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

file(READ "${LOGGING}" logging_after)
string(FIND "${logging_after}" "inline Logger *Logger::Shared()" logging_pos)
if(logging_pos EQUAL -1)
    message(FATAL_ERROR
            "patch-dobby-arm32: ${LOGGING} still defines Logger::Shared() without inline")
endif()
