cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "../lib/FurnaceBench")
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(hardware_simulator)
