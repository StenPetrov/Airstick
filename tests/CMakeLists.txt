cmake_minimum_required(VERSION 3.22)
project(airstick_host_tests LANGUAGES CXX)
enable_testing()
add_executable(airstick_tests
    test_main.cpp
    ../components/crsf/crsf.cpp
    ../components/input_state/input_state.cpp
    ../components/mapping/mapping.cpp)
target_compile_features(airstick_tests PRIVATE cxx_std_17)
target_include_directories(airstick_tests PRIVATE
    ../components/crsf/include ../components/input_state/include
    ../components/mapping/include ../components/hid_config/include
    ../components/boot_recovery/include ../components/usb_hid/include)
if(MSVC)
    target_compile_options(airstick_tests PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(airstick_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    option(AIRSTICK_SANITIZERS "Enable address and undefined-behavior sanitizers" OFF)
    if(AIRSTICK_SANITIZERS)
        target_compile_options(airstick_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(airstick_tests PRIVATE -fsanitize=address,undefined)
    endif()
endif()
add_test(NAME airstick_core COMMAND airstick_tests)
