#ifndef TEST_APP_LOGLEVEL_HPP
#define TEST_APP_LOGLEVEL_HPP

#include "etl/string.h"

#include <cstdint>

namespace HeatTreatFurnace::Log
{
    enum class LogLevel: std::uint8_t
    {
        None, // No logging
        Error, // Error level
        Warn, // Warning level
        Info, // Information level
        Debug, // Debug level
        Verbose // Verbose level
    };

    inline constexpr size_t MAX_LOG_LEVEL_NAME_LENGTH = 16;
    inline constexpr size_t MAX_LOG_LEVELS = 6;

    inline etl::string<MAX_LOG_LEVEL_NAME_LENGTH> ToString(LogLevel aLogLevel)
    {
        etl::string<MAX_LOG_LEVEL_NAME_LENGTH> name;

        switch (aLogLevel)
        {
        case LogLevel::None:
            name = "None";
            break;
        case LogLevel::Error:
            name = "Error";
            break;
        case LogLevel::Warn:
            name = "Warn";
            break;
        case LogLevel::Info:
            name = "Info";
            break;
        case LogLevel::Debug:
            name = "Debug";
            break;
        case LogLevel::Verbose:
            name = "Verbose";
            break;
        default:
            name = "Unknown";
            break;
        }

        return name;
    }
}

#endif //TEST_APP_LOGLEVEL_HPP
