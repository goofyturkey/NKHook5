if(MSVC)
    add_compile_options(
            $<$<CONFIG:>:/MT> #---------|
            $<$<CONFIG:Debug>:/MTd> #---|-- Statically link the runtime libraries
            $<$<CONFIG:Release>:/MT> #--|
    )
endif()

if(NKHOOK_ANDROID_APP)
    add_library(DevKit SHARED AndroidBridge.cpp)
else()
    add_executable(DevKit main.cpp)
endif()

target_sources(DevKit PRIVATE
    "Settings.cpp"
    "FeatureMgr.cpp"
    "GuiOperations.cpp"
)

add_subdirectory(Features)
add_subdirectory(Packager)
add_subdirectory(Proj)
add_subdirectory(Util)

target_link_libraries(DevKit PRIVATE Common binpack)

if(NOT NKHOOK_ANDROID_APP)
    install(TARGETS DevKit RUNTIME DESTINATION bin)
endif()
