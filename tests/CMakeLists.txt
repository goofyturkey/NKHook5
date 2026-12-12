add_executable(DevKitPortabilityTests portability.cpp)
target_link_libraries(DevKitPortabilityTests PRIVATE Common)
add_test(NAME devkit-portability COMMAND DevKitPortabilityTests)

if(NKHOOK_BUILD_DEVKIT AND NOT NKHOOK_ANDROID_APP)
    add_executable(DevKitGuiTests gui_operations.cpp
        ../DevKit/GuiOperations.cpp ../DevKit/Settings.cpp ../DevKit/FeatureMgr.cpp)
    # Reuse the same feature implementation sources, not a test-only engine.
    get_target_property(_devkit_sources DevKit SOURCES)
    foreach(_source IN LISTS _devkit_sources)
        if(_source MATCHES "/(Features|Packager|Proj|Util)/.*\\.cpp$")
            target_sources(DevKitGuiTests PRIVATE ${_source})
        endif()
    endforeach()
    target_link_libraries(DevKitGuiTests PRIVATE Common binpack)
    add_test(NAME devkit-gui COMMAND DevKitGuiTests)
endif()

if(NKHOOK_BUILD_DEVKIT AND NOT NKHOOK_ANDROID_APP AND NOT CMAKE_CROSSCOMPILING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME devkit-cli
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/devkit_smoke.py $<TARGET_FILE:DevKit>)
endif()
