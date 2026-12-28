cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "../lib/HeatTreatFurnace" "components")
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(furnace)
