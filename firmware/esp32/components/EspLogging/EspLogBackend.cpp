#include "EspLogBackend.hpp"

#include <esp_log.h>

namespace Esp32
{
    using HeatTreatFurnace::Log::LogLevel;

    namespace
    {
        // ESP-IDF remembers the tag's address, so it can't be the domain, which may be temporary
        constexpr const char* TAG = "furnace";

        esp_log_level_t Convert(LogLevel aLevel)
        {
            switch (aLevel)
            {
            case LogLevel::Error:
                return ESP_LOG_ERROR;
            case LogLevel::Warn:
                return ESP_LOG_WARN;
            case LogLevel::Info:
                return ESP_LOG_INFO;
            case LogLevel::Debug:
                return ESP_LOG_DEBUG;
            case LogLevel::Verbose:
                return ESP_LOG_VERBOSE;
            case LogLevel::None:
            default:
                return ESP_LOG_NONE;
            }
        }
    }

    void EspLogBackend::WriteLog(LogLevel aLevel, etl::string_view aDomain, etl::string_view aMessage)
    {
        if (ShouldLog(aLevel))
        {
            ESP_LOG_LEVEL(Convert(aLevel), TAG, "[%.*s] %.*s", static_cast<int>(aDomain.size()), aDomain.data(),
                          static_cast<int>(aMessage.size()), aMessage.data());
        }
    }
}
