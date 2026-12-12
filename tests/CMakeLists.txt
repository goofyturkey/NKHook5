add_executable(DevKitPortabilityTests portability.cpp)
target_link_libraries(DevKitPortabilityTests PRIVATE Common)
add_test(NAME devkit-portability COMMAND DevKitPortabilityTests)

if(NKHOOK_BUILD_DEVKIT AND NOT CMAKE_CROSSCOMPILING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME devkit-cli
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/devkit_smoke.py $<TARGET_FILE:DevKit>)
endif()
