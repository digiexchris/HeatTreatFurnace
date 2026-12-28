# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.28.3)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# FetchContent_Declare(
#        fmt
#        GIT_REPOSITORY https://github.com/fmtlib/fmt
#        GIT_TAG e69e5f977d458f2650bb346dadf2ad30c5320281) # 10.2.1
#FetchContent_MakeAvailable(fmt)

# ETL and FMT are added by parent CMakeLists.txt when building host apps
# For ESP-IDF builds, these are handled as components
if(NOT TARGET etl::etl)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../etl-20.44.2 ETLCPP)
endif()
if(NOT TARGET fmt::fmt)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../fmt-12.1.0 FMT)
endif()

# FlatBuffers include path (header-only library)
set(FLATBUFFERS_INCLUDE_DIR ${CMAKE_CURRENT_LIST_DIR}/../flatbuffers-23.5.26/include)

add_library(HeatTreatFurnace
        App/FurnaceApp.cpp
        Control/ControlTypes.cpp
        Control/ProfileRunner.cpp
        Control/ModeController.cpp
        Control/HeatRegulator.cpp
        Control/SsrTimer.cpp
        Control/PowerSelfTest.cpp
        Control/SafetyMonitor.cpp
        Control/OutputGate.cpp
        Control/Mailbox.cpp
        Control/FaultCounter.cpp
        Control/CurrentMeter.cpp
        Control/ElementTable.cpp
        Control/SsrMonitor.cpp
        Control/RiseMonitor.cpp
        Control/ControlLoop.cpp
        Log/LogBackend.hpp
        Log/LogService.cpp
        Log/LogService.hpp
        Log/ConsoleLogBackend.cpp
        Log/ConsoleLogBackend.hpp
        Panel/FrontPanel.cpp
        Panel/FrontPanelDraw.cpp
        Panel/PanelInput.cpp
        Panel/PanelScreen.cpp
        Panel/PanelText.cpp
        Pid/PidController.cpp
        Settings/Preferences.cpp
        Settings/PreferencesStore.cpp
        Storage/ElementStore.cpp
        Storage/FurnaceClock.cpp
        Storage/HistoryStore.cpp
        Storage/IFileStore.cpp
        Storage/LogStore.cpp
        Storage/LastRunStore.cpp
        Storage/ProfileStore.cpp
        Storage/ProfileText.cpp
        Storage/RunRecorder.cpp
        Storage/SafetyRecorder.cpp
        Storage/SafetyStorage.cpp
        Text/Equipment.cpp
        Text/Fields.cpp
        Text/JsonReader.cpp
        Communication/Messages.cpp
        Communication/MessageCodec.cpp
        Communication/SnapshotConverter.cpp
        Communication/FurnaceMessageHandler.cpp
)

set(FIRMWARE_VERSION_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/FirmwareVersion.cpp)
add_custom_target(FirmwareVersion
        COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_CURRENT_LIST_DIR} -DOUTPUT=${FIRMWARE_VERSION_SOURCE}
        -P ${CMAKE_CURRENT_LIST_DIR}/../../cmake/FirmwareVersion.cmake
        BYPRODUCTS ${FIRMWARE_VERSION_SOURCE})
target_sources(HeatTreatFurnace PRIVATE ${FIRMWARE_VERSION_SOURCE})
add_dependencies(HeatTreatFurnace FirmwareVersion)

target_link_libraries(HeatTreatFurnace PUBLIC etl::etl fmt::fmt-header-only)

set_property(TARGET HeatTreatFurnace PROPERTY CXX_STANDARD 23)
target_include_directories(HeatTreatFurnace PUBLIC . ${FLATBUFFERS_INCLUDE_DIR})

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(HeatTreatFurnace PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wnon-virtual-dtor -Wold-style-cast)
endif ()
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(HeatTreatFurnace PRIVATE
            -Werror)
endif ()
