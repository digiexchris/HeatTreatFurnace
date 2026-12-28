#pragma once

#include <array>
#include <cstdint>
#include <cstddef>
#include <chrono>

namespace Simulator::Config
{
    // WebSocket server configuration
    constexpr uint16_t DEFAULT_PORT = 5173;
    constexpr const char* WS_PATH = "/ws";

    // Simulated furnace. Full power levels off at about 1450 °C
    constexpr float HEATER_POWER = 0.5f; // degC/sec at full power, before losses
    constexpr float COOLING_COEFFICIENT = 0.00035f; // Heat loss in degC/sec per degC above ambient
    constexpr float OPEN_LID_COOLING = 8.0f; ///< Times faster than with the lid closed
    constexpr float CASE_TEMP_FACTOR = 0.03f; // Case temp is this fraction of kiln temp above ambient
    constexpr float ELEMENT_CURRENT = 30.0f; // Amps, when cold
    /// Resistance of Kanthal A-1 compared with cold, at every 100 degC from 0 to 1400. From its datasheet's
    /// "temperature factor of resistivity", which is rounded to 0.01
    constexpr std::array<float, 15> ELEMENT_RESISTANCE{1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.01f, 1.02f, 1.02f, 1.03f, 1.03f, 1.04f, 1.04f, 1.04f, 1.04f, 1.05f};
    constexpr float ELEMENT_RESISTANCE_STEP = 100.0f;
    constexpr float BOARD_WARMTH = 5.0f; // degC above ambient, from its own electronics
    constexpr float BOARD_TEMP_FACTOR = 0.6f; // The board is near the case, and gets this share of its temperature above ambient
    constexpr std::chrono::nanoseconds HALF_MAINS_CYCLE{8333333}; // 60 Hz
    constexpr float OVERHEATED_CASE_TEMP = 90.0f; // degC, for the simulated fault
    constexpr float THERMOCOUPLE_TIME = 10.0f; // Seconds to settle after being moved
    constexpr std::chrono::milliseconds LID_CHATTER{300}; ///< Time between changes of a chattering lid switch

    /// What the furnace is like, unless changed: one for each SimulatedCondition, and the limits
    struct Condition
    {
        float normal;
        float lowest;
        float highest;
    };
    constexpr std::array<Condition, 8> CONDITIONS{{
        {20.0f, -30.0f, 60.0f}, // Room temperature
        {100.0f, 50.0f, 150.0f}, // Line voltage
        {0.0f, 0.0f, 90.0f}, // Element wear
        {100.0f, 5.0f, 500.0f}, // Heater power
        {100.0f, 5.0f, 1000.0f}, // Heat capacity
        {0.0f, 0.0f, 1000.0f}, // SSR delay, besides waiting for the mains to cross zero
        {100.0f, 0.0f, 5000.0f}, // K1 delay
        {50.0f, 0.0f, 5000.0f}, // K2 delay
    }};

    // Reboot after a firmware update
    constexpr std::chrono::milliseconds REBOOT_DELAY{300}; // Time for the reply to reach the browser
    constexpr std::chrono::milliseconds BOOT_TIME{2000};

    // Timing configuration
    constexpr uint32_t TICK_INTERVAL_MS = 100; // Main loop tick interval
    constexpr uint32_t STATE_BROADCAST_INTERVAL_MS = 500; // How often to broadcast state
    constexpr float MIN_TIME_SCALE = 1.0f;
    constexpr float MAX_TIME_SCALE = 100.0f;
    constexpr float DEFAULT_TIME_SCALE = 1.0f;

    // Size limits for ETL containers
    constexpr size_t MAX_PATH_LENGTH = 256;
    constexpr size_t MAX_ASSET_SIZE = 1 * 1024 * 1024; // 1MB max for web assets
    constexpr size_t MAX_CLIENTS = 8; // Max WebSocket clients
    constexpr size_t MAX_UPLOAD_SIZE = 1536 * 1024; // One firmware slot on a 4 MB ESP32

    // Storage
    constexpr uint64_t STORAGE_SIZE = 960 * 1024; // The space on a 4 MB ESP32 after the firmware
    constexpr size_t HISTORY_POINTS = 8640; // 24 hours
    constexpr std::chrono::seconds HISTORY_INTERVAL{10};
    constexpr const char* PROFILES_DIR = "profiles/";

    // Web asset serving
    constexpr const char* DEFAULT_WEB_ROOT = "../../../frontend/dist/";
}

