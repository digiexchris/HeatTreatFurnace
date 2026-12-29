#include "EspLogBackend.hpp"

#include <esp_log_timestamp.h>
#include <fmt/format.h>

#include <string>
#include <string_view>
#include <unistd.h>

namespace Esp32
{
    using HeatTreatFurnace::Log::LogLevel;

    namespace
    {
        const char* GetLetter(LogLevel aLevel)
        {
            switch (aLevel)
            {
            case LogLevel::Error:
                return "E";
            case LogLevel::Warn:
                return "W";
            case LogLevel::Info:
                return "I";
            case LogLevel::Debug:
                return "D";
            case LogLevel::Verbose:
            case LogLevel::None:
            default:
                return "V";
            }
        }
    }

    void EspLogBackend::WriteLog(LogLevel aLevel, etl::string_view aDomain, etl::string_view aMessage)
    {
        if (ShouldLog(aLevel))
        {
            // Laid out like ESP-IDF's own messages. Its logging macros and functions break MISRA rules, so this writes to the
            // console directly
            const std::string line = fmt::format("{} ({}) furnace: [{}] {}\n", GetLetter(aLevel), esp_log_timestamp(),
                                                 std::string_view(aDomain.data(), aDomain.size()),
                                                 std::string_view(aMessage.data(), aMessage.size()));
            static_cast<void>(write(STDOUT_FILENO, line.data(), line.size()));
        }
    }
}
