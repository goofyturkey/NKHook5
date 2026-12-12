# Desktop Windows keeps its existing ABI-compatible prebuilt libraries.
# Android/POSIX must compile every archive dependency for the target ABI.
if(NOT WIN32)
    include(FetchContent)
    FetchContent_Declare(portable_ziplib
        GIT_REPOSITORY https://github.com/Nelonn/ZipLib.git
        GIT_TAG 36878ba31023bd281ec07168c60eedfdfdb4327d
    )
    # The bundled bzip2 project otherwise enables its Python-based tests and
    # shared library even when only the static archive backend is needed.
    set(ENABLE_TESTS OFF)
    set(ENABLE_SHARED_LIB OFF)
    FetchContent_MakeAvailable(portable_ziplib)
    add_library(ZipLib INTERFACE)
    target_include_directories(ZipLib INTERFACE ${portable_ziplib_SOURCE_DIR}/Source/ZipLib)
    target_link_libraries(ZipLib INTERFACE ziplib)
    return()
endif()

message("BUILD_TYPE: " ${CMAKE_BUILD_TYPE})

add_library(bzip2 STATIC IMPORTED)
set_target_properties(bzip2 PROPERTIES IMPORTED_LOCATION "${CMAKE_CURRENT_LIST_DIR}/${CMAKE_BUILD_TYPE}/bzip2.lib")

add_library(lzma STATIC IMPORTED)
set_target_properties(lzma PROPERTIES IMPORTED_LOCATION "${CMAKE_CURRENT_LIST_DIR}/${CMAKE_BUILD_TYPE}/lzma.lib")

add_library(zlib STATIC IMPORTED)
set_target_properties(zlib PROPERTIES IMPORTED_LOCATION "${CMAKE_CURRENT_LIST_DIR}/${CMAKE_BUILD_TYPE}/zlib.lib")

add_library(ziplib_link STATIC IMPORTED)
set_target_properties(ziplib_link PROPERTIES IMPORTED_LOCATION "${CMAKE_CURRENT_LIST_DIR}/${CMAKE_BUILD_TYPE}/ZipLib.lib")

add_library(ZipLib INTERFACE)
target_include_directories(ZipLib INTERFACE "${CMAKE_CURRENT_LIST_DIR}/ZipLib")
target_link_libraries(ZipLib INTERFACE bzip2 lzma zlib ziplib_link)
