cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(airstick VERSION 0.1.0)
# Arduino 4.0.0 includes an IDF 6.1.1 HAL C aggregate from C++.
# Keep this upstream missing-field warning nonfatal only for that component.
idf_component_get_property(arduino_lib espressif__arduino-esp32 COMPONENT_LIB)
target_compile_options(${arduino_lib} PRIVATE -Wno-error=missing-field-initializers)
