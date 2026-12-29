#ifndef HEATTREATFURNACE_LOG_LOG_SERVICE_HPP
#define HEATTREATFURNACE_LOG_LOG_SERVICE_HPP

#include "LogBackend.hpp"
#include <etl/vector.h>

#include "fmt/base.h"

namespace HeatTreatFurnace::Log
{
    inline constexpr uint16_t MAX_LOG_BACKENDS = 4;
    inline constexpr size_t MAX_MESSAGE_LENGTH = 256;
    using LogMessage = etl::string<MAX_MESSAGE_LENGTH>;
    using LogDomain = etl::string<24>;

    class LogService
    {
    public:
        using LogBackendVec = etl::vector<LogBackend*, MAX_LOG_BACKENDS>;

        template <typename... Args>
        explicit LogService(Args*... aBackends)
        {
            (myBackends.push_back(aBackends), ...);
        }

        template <typename... Args>
        void Log(LogLevel aLevel, const etl::string_view& aDomain, const etl::string_view& aFormat, Args&&... aArgs)
        {
            const LogMessage message(fmt::format(fmt::runtime(aFormat), aArgs...).c_str());

            for (auto backend : myBackends)
            {
                backend->WriteLog(aLevel, aDomain, message);
            }
        }

    private:
        LogBackendVec myBackends;
    };
} //namespace Log

#endif // HEATTREATFURNACE_LOG_LOG_SERVICE_HPP
