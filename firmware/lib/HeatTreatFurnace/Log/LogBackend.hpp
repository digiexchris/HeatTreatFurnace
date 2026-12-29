#ifndef HEATTREATFURNACE_LOG_LOG_BACKEND_HPP
#define HEATTREATFURNACE_LOG_LOG_BACKEND_HPP

#include "LogLevel.hpp"

namespace HeatTreatFurnace::Log
{
    class LogBackend
    {
    public:
        explicit LogBackend(LogLevel aMinLogLevel) :
            myMinLogLevel(aMinLogLevel)
        {
        }

        virtual ~LogBackend() = default;
        LogBackend(const LogBackend&) = delete;
        LogBackend& operator=(const LogBackend&) = delete;
        LogBackend(LogBackend&&) = delete;
        LogBackend& operator=(LogBackend&&) = delete;

        virtual void WriteLog(LogLevel aLevel, etl::string_view aDomain, etl::string_view aMessage) = 0;

    protected:
        // In general, log if requested level is <= configured level (lower numeric value = higher priority)
        // None=0, Error=1, Warn=2, Info=3, Debug=4, Verbose=5
        [[nodiscard]] bool ShouldLog(LogLevel aLevel) const
        {
            return (aLevel != LogLevel::None) && (aLevel <= myMinLogLevel);
        }

    private:
        LogLevel myMinLogLevel;
    };
} // namespace log

#endif // HEATTREATFURNACE_LOG_LOG_BACKEND_HPP
