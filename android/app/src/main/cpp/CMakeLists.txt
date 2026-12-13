cmake_minimum_required(VERSION 3.22)
project(NKHook5Android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT ANDROID)
    message(FATAL_ERROR "This CMake project must be built with the Android NDK.")
endif()

include(FetchContent)

# nlohmann/json -- single header, used by the merge engine.
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# Dobby -- ARM32 inline hooking for the 32-bit build.
#
# Master no longer carries a working ARM32 backend: the 2023 CodeMemBuffer
# refactor (jmpews/Dobby a588a0df35) deleted source/MemoryAllocator/CodeBuffer/
# and migrated arm64/x64, leaving core/assembler/assembler-arm.h and the ARM
# relocation/trampoline sources on the old API. So 32-bit builds pin the last
# pre-refactor commit, which still has the complete ARM32 path. None of the
# arm64 source patches apply (the @PAGE closure-bridge fixups only affect
# arm64); it needs one of its own, below.
if(ANDROID_ABI STREQUAL "armeabi-v7a")
    # No GIT_SHALLOW: this commit is not the tip of any branch, so a shallow
    # clone cannot resolve it.
    FetchContent_Declare(
        dobby
        GIT_REPOSITORY https://github.com/jmpews/Dobby.git
        GIT_TAG        e9fe7fbecae47a2287e761080f8b1133cc22e8fa
    )
    set(DOBBY_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
    set(DOBBY_BUILD_TEST OFF CACHE BOOL "" FORCE)
    # NearBranch pulls in an arm64-only trampoline; harmless (it is compiled
    # out) but pointless for a 32-bit build.
    set(NearBranch OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(dobby)

    # `Logger::Shared()` is defined in Dobby's logging header without `inline`,
    # so every object that includes it emits a strong definition and the
    # libnkhook.so link fails with a duplicate symbol. One-line fix; see the
    # script for details.
    FetchContent_GetProperties(dobby)
    if(NOT dobby_SOURCE_DIR)
        message(FATAL_ERROR "FetchContent did not report a source dir for Dobby")
    endif()
    execute_process(
        COMMAND ${CMAKE_COMMAND}
                -DDOBBY_SOURCE_DIR=${dobby_SOURCE_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch-dobby-arm32.cmake
        RESULT_VARIABLE nkhook_dobby_arm32_patch_result
    )
    if(NOT nkhook_dobby_arm32_patch_result EQUAL 0)
        message(FATAL_ERROR
                "Patching Dobby (ARM32) failed (exit ${nkhook_dobby_arm32_patch_result})")
    endif()

else()

# Dobby -- ARM64 inline hooking (replaces PolyHook2/Zydis, which are x86-only).
# Pinned to the master commit current when this port was written.
FetchContent_Declare(
    dobby
    GIT_REPOSITORY https://github.com/jmpews/Dobby.git
    GIT_TAG        5dfc8546954ce3b3198132ab13fddb89ee92cdd7
    GIT_SHALLOW    TRUE
)
set(DOBBY_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(DOBBY_BUILD_TEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(dobby)

# Dobby's master branch does not build against a current Android NDK / LLVM
# out of the box: the ARM64 closure bridge uses Mach-O relocations, one header
# has an include cycle around OSMemory, and two sources use stale member and
# field names. Patch them now, before anything compiles -- all four files are
# compile-time inputs, so doing it after add_subdirectory (which is what
# MakeAvailable does) is early enough. See cmake/patch-dobby.cmake.
FetchContent_GetProperties(dobby)
if(NOT dobby_SOURCE_DIR)
    message(FATAL_ERROR "FetchContent did not report a source dir for Dobby")
endif()
execute_process(
    COMMAND ${CMAKE_COMMAND}
            -DDOBBY_SOURCE_DIR=${dobby_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch-dobby.cmake
    RESULT_VARIABLE nkhook_dobby_patch_result
)
if(NOT nkhook_dobby_patch_result EQUAL 0)
    message(FATAL_ERROR
            "Patching Dobby failed (exit ${nkhook_dobby_patch_result})")
endif()

endif() # ANDROID_ABI armeabi-v7a

# --- libnkhook -------------------------------------------------------------
add_library(nkhook SHARED
    nkhook/main.cpp
    nkhook/loader.cpp
    nkhook/log.cpp
    nkhook/crash.cpp
    nkhook/elf_util.cpp
    nkhook/hook.cpp
    nkhook/zip/minizip.cpp
    nkhook/util/Glob.cpp
    nkhook/util/MergedDocument.cpp
    nkhook/util/FlagManager.cpp
    nkhook/util/Xml/ReflectedDocument.cpp
    nkhook/extensions/Extensions.cpp
    nkhook/assets/Asset.cpp
    nkhook/assets/ModInfo.cpp
    nkhook/assets/ModArchive.cpp
    nkhook/assets/ModAssetSource.cpp
    nkhook/assets/AssetServer.cpp
    nkhook/patches/PatchManager.cpp
    nkhook/patches/FactorySingletons.cpp
    nkhook/patches/FlagRegistration.cpp
    nkhook/patches/LicenseSpoof.cpp
)

target_include_directories(nkhook PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    # rapidxml 1.13, vendored from Common/thirdparty so the Android project
    # stays self-contained. Header-only; used by the .rxml reflection pass.
    ${CMAKE_CURRENT_SOURCE_DIR}/nkhook/thirdparty/rapidxml-1.13
)

target_link_libraries(nkhook PRIVATE
    dobby_static
    nlohmann_json::nlohmann_json
    z
    android
    log
)

# --- liblauncherfix --------------------------------------------------------
# Patches libnative's PLT so fopen/rename land in the launcher's data directory
# instead of the game's private dir (Geode's launcher-fix, adapted).
add_library(launcherfix SHARED
    launcher-fix.cpp
)
target_link_libraries(launcherfix PRIVATE log android)
