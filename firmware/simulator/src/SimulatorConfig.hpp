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

    constexpr std::chrono::nanoseconds HALF_MAINS_CYCLE{8333333}; // 60 Hz
    constexpr double OVERHEATED_CASE_TEMP = 90.0; // degC, for the simulated fault
    constexpr size_t CONDITION_COUNT = 8; ///< Those in SimulatedCondition. FurnaceBench has more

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

