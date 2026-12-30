# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.28.3)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
SET(CMAKE_BUILD_TYPE Debug)
include(FetchContent)

FetchContent_Declare(
        DocTest
        GIT_REPOSITORY "https://github.com/doctest/doctest"
        GIT_TAG "1da23a3e8119ec5cce4f9388e91b065e20bf06f5"
)

FetchContent_MakeAvailable(DocTest)

FetchContent_Declare(
        trompeloeil
        GIT_REPOSITORY https://github.com/rollbear/trompeloeil.git
        GIT_TAG v49)

FetchContent_MakeAvailable(trompeloeil)

#project(test_app)

# HeatTreatFurnace is added by parent CMakeLists.txt

add_executable(test_app
        main/test.cpp
        main/Control/test_StateTable.cpp
        main/Control/test_ControlLoop.cpp
        main/Control/test_ControlLoopRecords.cpp
        main/Control/test_ControlParts.cpp
        main/Control/test_ProfileRunner.cpp
        main/Control/test_SsrTimer.cpp
        main/Control/test_Safety.cpp
        main/Simulator/test_SimulatedFurnace.cpp
        ../simulator/src/SimulatedFurnace.cpp
        main/Bench/test_Bench.cpp
        main/Bench/test_FurnaceModel.cpp
        main/Bench/test_BenchChips.cpp
        main/Control/test_ElementTable.cpp
        main/Storage/test_ElementStore.cpp
        main/Storage/test_SafetyRecorder.cpp
        main/Storage/test_Profiles.cpp
        main/Storage/test_Stores.cpp
        main/Sensors/test_CurrentSampler.cpp
        main/Sensors/test_Debouncer.cpp
        main/Sensors/test_Thermocouple.cpp
        main/Settings/test_Preferences.cpp
        main/Text/test_Text.cpp
        main/App/test_FurnaceApp.cpp
        main/Panel/test_PanelInput.cpp
        main/Panel/test_FrontPanel.cpp
        main/Panel/test_PanelScreens.cpp
        main/Log/test_LogBackend.cpp
        main/Pid/test_PidController.cpp
        main/Communication/test_MessageCodec.cpp
        main/Communication/test_FurnaceMessageHandler.cpp
        main/Communication/test_SnapshotConverter.cpp
        main/Communication/test_WebAssets.cpp
)

target_link_libraries(test_app
        HeatTreatFurnace
        FurnaceBench
        doctest::doctest
        trompeloeil::trompeloeil
)

target_include_directories(test_app PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/main/Communication
        ${CMAKE_CURRENT_SOURCE_DIR}/../simulator/src
)

target_compile_definitions(test_app PRIVATE
        PROFILE_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../testdata/profiles"
        CONFIG_FILE="${CMAKE_CURRENT_SOURCE_DIR}/../../frontend/config.conf"
        PANEL_PICTURES="${CMAKE_CURRENT_SOURCE_DIR}/../../testdata/panel/screens.txt"
)

set_target_properties(test_app PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
)
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # Otherwise clang accepts some newer features with only a warning
    target_compile_options(test_app PRIVATE -Werror=c++20-extensions)
endif ()
add_test(NAME test_app COMMAND test_app)
