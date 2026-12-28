#pragma once

#include "Log/LogBackend.hpp"

namespace Esp32
{
    /// Passes the library's log messages to ESP-IDF's logger
    class EspLogBackend : public HeatTreatFurnace::Log::LogBackend
    {
    public:
        using LogBackend::LogBackend;

        void WriteLog(HeatTreatFurnace::Log::LogLevel aLevel, etl::string_view aDomain, etl::string_view aMessage) override;
    };
}
