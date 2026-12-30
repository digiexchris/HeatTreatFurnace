cmake_minimum_required(VERSION 3.28.3)

set(FURNACE_SOURCES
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
        Log/LogService.hpp
        Log/ConsoleLogBackend.cpp
        Log/ConsoleLogBackend.hpp
        Panel/FrontPanel.cpp
        Panel/FrontPanelDraw.cpp
        Panel/PanelInput.cpp
        Panel/PanelScreen.cpp
        Panel/PanelText.cpp
        Pid/PidController.cpp
        Sensors/CurrentSampler.cpp
        Sensors/Debouncer.cpp
        Sensors/Thermocouple.cpp
        Sensors/ThermocoupleChips.cpp
        Sensors/ThermocoupleCurve.cpp
        Settings/Preferences.cpp
        Settings/PreferencesStore.cpp
        Storage/CalibrationText.cpp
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
        Communication/WebAssets.cpp
        Communication/MessageCodec.cpp
        Communication/SnapshotConverter.cpp
        Communication/FurnaceMessageHandler.cpp
)

if (ESP_PLATFORM)
    # ETL and fmt are used as headers only. An error in either throws, nothing catches it, and the ESP32 restarts with its outputs off
    idf_component_register(SRCS ${FURNACE_SOURCES} INCLUDE_DIRS . LDFRAGMENTS linker.lf)
    target_include_directories(${COMPONENT_LIB} SYSTEM PUBLIC
            ../etl-20.44.2/include ../fmt-12.1.0/include ../flatbuffers-23.5.26/include)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC FMT_HEADER_ONLY=1)
    set(FURNACE_TARGET ${COMPONENT_LIB})
else ()
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    if (NOT TARGET etl::etl)
        add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../etl-20.44.2 ETLCPP)
    endif ()
    if (NOT TARGET fmt::fmt)
        add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../fmt-12.1.0 FMT)
    endif ()
    # Compiles every header, so that the MISRA and clang-tidy checks can't miss one that no source includes
    file(GLOB_RECURSE FURNACE_HEADERS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/*.hpp)
    list(TRANSFORM FURNACE_HEADERS REPLACE "(.+)" "#include \"\\1\"")
    list(JOIN FURNACE_HEADERS "\n" FURNACE_INCLUDES)
    file(CONFIGURE OUTPUT AllHeaders.cpp CONTENT "@FURNACE_INCLUDES@\n" @ONLY)
    add_library(HeatTreatFurnace ${FURNACE_SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/AllHeaders.cpp)
    set(FURNACE_TARGET HeatTreatFurnace)
endif ()

set(FIRMWARE_VERSION_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/FirmwareVersion.cpp)
add_custom_target(FirmwareVersion
        COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_CURRENT_LIST_DIR} -DOUTPUT=${FIRMWARE_VERSION_SOURCE}
        -P ${CMAKE_CURRENT_LIST_DIR}/../../cmake/FirmwareVersion.cmake
        BYPRODUCTS ${FIRMWARE_VERSION_SOURCE})
target_sources(${FURNACE_TARGET} PRIVATE ${FIRMWARE_VERSION_SOURCE})
add_dependencies(${FURNACE_TARGET} FirmwareVersion)

# Regional number formats aren't used, and would add about 200 KB to the ESP32's firmware
target_compile_definitions(${FURNACE_TARGET} PUBLIC FMT_USE_LOCALE=0)

if (ESP_PLATFORM)
    target_compile_options(${FURNACE_TARGET} PRIVATE -std=c++17)
    return()
endif ()

target_link_libraries(HeatTreatFurnace PUBLIC etl::etl fmt::fmt-header-only)

set_target_properties(HeatTreatFurnace PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_include_directories(HeatTreatFurnace PUBLIC . ${CMAKE_CURRENT_LIST_DIR}/../flatbuffers-23.5.26/include)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(HeatTreatFurnace PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wnon-virtual-dtor -Wold-style-cast)
endif ()
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(HeatTreatFurnace PRIVATE
            -Werror)
endif ()
