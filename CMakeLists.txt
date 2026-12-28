# Host build: the shared library, unit tests, and simulator.
# The ESP32 application is a separate ESP-IDF project: idf.py -C firmware/esp32 build
cmake_minimum_required(VERSION 3.28.3)

project(host_apps LANGUAGES C CXX)

option(FURNACE_BUILD_TESTS "Build the unit tests" ON)
option(FURNACE_BUILD_SIMULATOR "Build the simulator (needs OpenSSL and zlib)" ON)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/firmware/lib)

add_subdirectory(firmware/lib/etl-20.44.2)
add_subdirectory(firmware/lib/fmt-12.1.0)
add_subdirectory(firmware/lib/HeatTreatFurnace)
add_subdirectory(firmware/lib/FurnaceBench)

if (FURNACE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(firmware/test-app)
endif ()

if (FURNACE_BUILD_SIMULATOR)
    add_subdirectory(firmware/simulator)
endif ()
