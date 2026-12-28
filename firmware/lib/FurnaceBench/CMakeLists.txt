# The simulated furnace, shared by the PC simulator and the hardware simulator. No dependencies
set(FURNACE_BENCH_SOURCES
        Bench.cpp
        FurnaceModel.cpp
        MainsWave.cpp
        Max31855.cpp
)

if (ESP_PLATFORM)
    idf_component_register(SRCS ${FURNACE_BENCH_SOURCES} INCLUDE_DIRS "..")
    return()
endif ()

add_library(FurnaceBench STATIC ${FURNACE_BENCH_SOURCES})
target_include_directories(FurnaceBench PUBLIC ${CMAKE_CURRENT_LIST_DIR}/..)
set_target_properties(FurnaceBench PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(FurnaceBench PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror)
endif ()
