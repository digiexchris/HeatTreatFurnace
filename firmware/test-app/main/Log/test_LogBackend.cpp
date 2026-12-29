#include <doctest/doctest.h>
#include "Log/LogBackend.hpp"
#include "Log/LogLevel.hpp"

namespace HeatTreatFurnace::Test
{
    namespace
    {
        class ExposedLogBackend : public Log::LogBackend
        {
        public:
            using LogBackend::LogBackend;
            using LogBackend::ShouldLog;

            void WriteLog(Log::LogLevel, etl::string_view, etl::string_view) override
            {
            }
        };
    }

    TEST_SUITE("LogBackend")
    {
        TEST_CASE("Logs messages at or above the configured severity")
        {
            const ExposedLogBackend backend(Log::LogLevel::Warn);

            CHECK(backend.ShouldLog(Log::LogLevel::Error));
            CHECK(backend.ShouldLog(Log::LogLevel::Warn));
            CHECK_FALSE(backend.ShouldLog(Log::LogLevel::Info));
            CHECK_FALSE(backend.ShouldLog(Log::LogLevel::None));
        }

        TEST_CASE("Reports the level it was given")
        {
            ExposedLogBackend backend(Log::LogLevel::Warn);
            CHECK(backend.GetMinLevel() == Log::LogLevel::Warn);

            backend.SetMinLevel(Log::LogLevel::Debug);
            CHECK(backend.GetMinLevel() == Log::LogLevel::Debug);
        }

        TEST_CASE("Names every level")
        {
            CHECK(Log::ToString(Log::LogLevel::None) == "None");
            CHECK(Log::ToString(Log::LogLevel::Error) == "Error");
            CHECK(Log::ToString(Log::LogLevel::Warn) == "Warn");
            CHECK(Log::ToString(Log::LogLevel::Info) == "Info");
            CHECK(Log::ToString(Log::LogLevel::Debug) == "Debug");
            CHECK(Log::ToString(Log::LogLevel::Verbose) == "Verbose");
        }
    }
}
