#ifndef HEATTREATFURNACE_TEST_RECORDING_LOG_HPP
#define HEATTREATFURNACE_TEST_RECORDING_LOG_HPP

#include "Log/LogBackend.hpp"
#include "Log/LogService.hpp"

#include <string>
#include <vector>

namespace HeatTreatFurnace::Test
{
    /// Keeps every message, so that a test can check what the user was told
    struct RecordingLog : Log::LogBackend
    {
        struct Entry
        {
            Log::LogLevel level;
            std::string text;
        };

        std::vector<Entry> entries;
        Log::LogService logger{this};

        RecordingLog()
            : LogBackend(Log::LogLevel::Verbose)
        {
        }

        void WriteLog(Log::LogLevel aLevel, etl::string_view, etl::string_view aMessage) override
        {
            entries.push_back({aLevel, std::string(aMessage.data(), aMessage.size())});
        }

        [[nodiscard]] int Count(const std::string& aPart) const
        {
            int count = 0;
            for (const Entry& entry : entries)
            {
                count += (entry.text.find(aPart) != std::string::npos) ? 1 : 0;
            }
            return count;
        }
    };
}

#endif
