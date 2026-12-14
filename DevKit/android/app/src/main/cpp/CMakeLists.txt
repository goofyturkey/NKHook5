cmake_minimum_required(VERSION 3.22)
project(devkit LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT ANDROID)
    message(FATAL_ERROR "This CMake project must be built with the Android NDK.")
endif()

include(FetchContent)

# nlohmann/json -- the DevKit documents (Merged/Stripped, Packager) speak it.
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# CLI11 -- FeatureMgr's option table (FeatureMgr.h includes CLI/CLI.hpp).
FetchContent_Declare(
    cli11
    GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
    GIT_TAG        v2.2.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(cli11)

# stb -- stb_image / stb_image_write behind Photo/PngPhoto/JPngPhoto.
# The repo ships no CMakeLists, so populate it and make an interface target.
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        21866938dc8288aec83f31bb02e655a0d3847cd7
    GIT_SHALLOW    FALSE
)
FetchContent_GetProperties(stb)
if(NOT stb_POPULATED)
    FetchContent_Populate(stb)
    add_library(stb INTERFACE)
    target_include_directories(stb INTERFACE ${stb_SOURCE_DIR})
endif()

# BinPack2D -- TextureStep/TextureRules. Header-only, no CMakeLists either.
FetchContent_Declare(
    binpack
    GIT_REPOSITORY https://github.com/chris-stones/BinPack2D.git
    GIT_TAG        4e0afccc401ce6bdf7575307d5b907e5dd9a4f08
    GIT_SHALLOW    FALSE
)
FetchContent_GetProperties(binpack)
if(NOT binpack_POPULATED)
    FetchContent_Populate(binpack)
    add_library(binpack INTERFACE)
    target_include_directories(binpack INTERFACE ${binpack_SOURCE_DIR})
endif()

# ZipLib -- JetFile/ModArchive/ZipBase. The desktop build links the prebuilt
# MSVC .libs from Common/thirdparty/ziplib (headers only there); Android
# builds the library from source. Only Source/ZipLib is added: the repo root
# also pulls in a Sample target that needs the Windows test framework.
FetchContent_Declare(
    ziplib
    GIT_REPOSITORY https://github.com/DreamyCecil/ZipLib.git
    GIT_TAG        ac0fb27f61cdc28d86cef35febc128c7e8aa31df
    GIT_SHALLOW    FALSE
)
FetchContent_GetProperties(ziplib)
if(NOT ziplib_POPULATED)
    FetchContent_Populate(ziplib)
    # Source/ZipLib/CMakeLists.txt calls target_compile_features on a
    # ZipLib_Sample target that only exists in the original solution;
    # retarget it at ZipLib itself before the subtree is configured.
    set(_zl_cmake "${ziplib_SOURCE_DIR}/Source/ZipLib/CMakeLists.txt")
    file(READ "${_zl_cmake}" _zl_text)
    string(REPLACE
        "target_compile_features(ZipLib_Sample PRIVATE cxx_std_11)"
        "target_compile_features(ZipLib PRIVATE cxx_std_11)"
        _zl_text "${_zl_text}")
    file(WRITE "${_zl_cmake}" "${_zl_text}")
    add_subdirectory("${ziplib_SOURCE_DIR}/Source/ZipLib" "${ziplib_BINARY_DIR}/ziplib")
endif()

# Repo root: DevKit/android/app/src/main/cpp -> six levels up.
get_filename_component(NKH_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../" ABSOLUTE)
if(NOT EXISTS "${NKH_ROOT}/Common/Logging/Logger.cpp")
    message(FATAL_ERROR "Could not locate the NKHook5 repo root from ${CMAKE_CURRENT_SOURCE_DIR} (resolved to ${NKH_ROOT})")
endif()

# --- libdevkit -------------------------------------------------------------
# The shared C++ feature core. This is the Android counterpart of the
# DevKit static library on desktop: Common (portable subset) + DevKit
# minus Gui/*, main.cpp and the Windows-only features (RunMod/Test/
# PackSprite are excluded from the source list below).
add_library(devkit SHARED
    devkit_jni.cpp

    # Common
    ${NKH_ROOT}/Common/Logging/Logger.cpp
    ${NKH_ROOT}/Common/Files/BmpPhoto.cpp
    ${NKH_ROOT}/Common/Files/File.cpp
    ${NKH_ROOT}/Common/Files/IFile.cpp
    ${NKH_ROOT}/Common/Files/JetFile.cpp
    ${NKH_ROOT}/Common/Files/JPngPhoto.cpp
    ${NKH_ROOT}/Common/Files/ModArchive.cpp
    ${NKH_ROOT}/Common/Files/Photo.cpp
    ${NKH_ROOT}/Common/Files/PngPhoto.cpp
    ${NKH_ROOT}/Common/Files/ZipBase.cpp
    ${NKH_ROOT}/Common/Mod/ModInfo.cpp
    ${NKH_ROOT}/Common/Sprites/SpriteExtract.cpp
    ${NKH_ROOT}/Common/Sprites/SpritePack.cpp
    ${NKH_ROOT}/Common/Sprites/Documents/Animation.cpp
    ${NKH_ROOT}/Common/Sprites/Documents/Cell.cpp
    ${NKH_ROOT}/Common/Sprites/Documents/FrameInfo.cpp
    ${NKH_ROOT}/Common/Sprites/Documents/InfoBase.cpp
    ${NKH_ROOT}/Common/Sprites/Documents/SpriteInfo.cpp
    ${NKH_ROOT}/Common/Sprites/Documents/SpriteTable.cpp
    ${NKH_ROOT}/Common/Sprites/Documents/XmlInfo.cpp
    ${NKH_ROOT}/Common/Sprites/Images/Image.cpp
    ${NKH_ROOT}/Common/Sprites/Images/MTImage.cpp
    ${NKH_ROOT}/Common/Threading/WorkerThread.cpp
    ${NKH_ROOT}/Common/Threading/WorkGroup.cpp
    ${NKH_ROOT}/Common/Extensions/Extension.cpp
    ${NKH_ROOT}/Common/Extensions/ExtensionManager.cpp
    ${NKH_ROOT}/Common/Extensions/JsonExtension.cpp
    ${NKH_ROOT}/Common/Extensions/Bloon/BloonFlagsExt.cpp
    ${NKH_ROOT}/Common/Extensions/Generic/FlagsExtension.cpp
    ${NKH_ROOT}/Common/Extensions/Generic/MergeIgnoreExtension.cpp
    ${NKH_ROOT}/Common/Extensions/StatusEffect/StatusFlagsExt.cpp
    ${NKH_ROOT}/Common/Extensions/Textures/SheetsExtension.cpp
    ${NKH_ROOT}/Common/Extensions/Tower/TowerFlagsExt.cpp
    ${NKH_ROOT}/Common/Extensions/Weapon/WeaponFlagsExt.cpp
    ${NKH_ROOT}/Common/Util/Glob.cpp
    ${NKH_ROOT}/Common/Util/Timer.cpp
    ${NKH_ROOT}/Common/Util/Json/MergedDocument.cpp
    ${NKH_ROOT}/Common/Util/Json/StrippedDocument.cpp
    ${NKH_ROOT}/Common/Util/Xml/ReflectedDocument.cpp

    # DevKit (minus Gui/*, main.cpp, RunMod/Test/PackSprite)
    ${NKH_ROOT}/DevKit/FeatureMgr.cpp
    ${NKH_ROOT}/DevKit/Settings.cpp
    ${NKH_ROOT}/DevKit/Proj/Project.cpp
    ${NKH_ROOT}/DevKit/Features/Feature.cpp
    ${NKH_ROOT}/DevKit/Features/Setup.cpp
    ${NKH_ROOT}/DevKit/Features/CreateMod.cpp
    ${NKH_ROOT}/DevKit/Features/UpdateMod.cpp
    ${NKH_ROOT}/DevKit/Features/RunMerge.cpp
    ${NKH_ROOT}/DevKit/Features/Package.cpp
    ${NKH_ROOT}/DevKit/Features/SplitSprite.cpp
    ${NKH_ROOT}/DevKit/Packager/ExtensionStep.cpp
    ${NKH_ROOT}/DevKit/Packager/JsonStep.cpp
    ${NKH_ROOT}/DevKit/Packager/LocStep.cpp
    ${NKH_ROOT}/DevKit/Packager/PackageStep.cpp
    ${NKH_ROOT}/DevKit/Packager/TextureStep.cpp
    ${NKH_ROOT}/DevKit/Packager/VanillaStep.cpp
    ${NKH_ROOT}/DevKit/Util/Prompt.cpp
    ${NKH_ROOT}/DevKit/Util/TextureRules.cpp
)

target_include_directories(devkit PRIVATE
    ${NKH_ROOT}/Common
    ${NKH_ROOT}/DevKit
    # rapidxml 1.13, vendored from Common/thirdparty (header-only).
    ${NKH_ROOT}/Common/thirdparty/rapidxml-1.13
)

target_link_libraries(devkit PRIVATE
    nlohmann_json::nlohmann_json
    CLI11::CLI11
    stb
    binpack
    ZipLib
)

# No -fopenmp on Android: the NDK's libomp.so is not copied into the APK by
# AGP, so linking it made dlopen("libdevkit.so") fail with UnsatisfiedLinkError
# and the app closed on startup. The #pragma omp loops simply run serially
# (SpriteExtract's omp_* calls are guarded by _OPENMP); the desktop build
# keeps MSVC /openmp from the root CMakeLists.
