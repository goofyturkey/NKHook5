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

# Dobby is only built for 64-bit. Its ARM32 backend does not compile -- see
# cpp/dobby_armv7/dobby.h -- and the v7a loader never hooks anyway, so the
# 32-bit build links a stub instead of the real library.
if(ANDROID_ABI STREQUAL "armeabi-v7a")
    add_library(dobby_static STATIC dobby_armv7/dobby_stub.cpp)
    target_include_directories(dobby_static PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/dobby_armv7
    )
    target_link_libraries(dobby_static PUBLIC log)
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
    nkhook/elf_util.cpp
    nkhook/hook.cpp
    nkhook/zip/minizip.cpp
    nkhook/util/Glob.cpp
    nkhook/util/MergedDocument.cpp
    nkhook/util/FlagManager.cpp
    nkhook/extensions/Extensions.cpp
    nkhook/assets/Asset.cpp
    nkhook/assets/ModInfo.cpp
    nkhook/assets/ModArchive.cpp
    nkhook/assets/ModAssetSource.cpp
    nkhook/assets/AssetServer.cpp
    nkhook/patches/PatchManager.cpp
    nkhook/patches/FactorySingletons.cpp
    nkhook/patches/FlagRegistration.cpp
)

target_include_directories(nkhook PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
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
