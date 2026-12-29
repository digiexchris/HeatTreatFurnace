#include <doctest/doctest.h>
#include "Log/ConsoleLogBackend.hpp"
#include "Log/LogBackend.hpp"
#include "Log/LogLevel.hpp"
#include "Log/LogService.hpp"

#include <iostream>
#include <sstream>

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

        TEST_CASE("The console gets what's important enough, with problems apart from the rest")
        {
            for (const bool isSeparate : {true, false})
            {
                std::ostringstream out;
                std::ostringstream problems;
                std::streambuf* const oldOut = std::cout.rdbuf(out.rdbuf());
                std::streambuf* const oldProblems = std::cerr.rdbuf(problems.rdbuf());
                Log::ConsoleLogBackend backend(Log::LogLevel::Info, isSeparate);
                Log::LogService service(&backend);
                service.Log(Log::LogLevel::Error, "A", "one {}", 1);
                service.Log(Log::LogLevel::Warn, "B", "two");
                service.Log(Log::LogLevel::Info, "C", "three");
                service.Log(Log::LogLevel::Debug, "D", "four");
                service.Log(Log::LogLevel::None, "E", "five");
                std::cout.rdbuf(oldOut);
                std::cerr.rdbuf(oldProblems);
                const std::string first = "[Error] [A] one 1\n[Warn] [B] two\n";
                CHECK(problems.str() == (isSeparate ? first : ""));
                CHECK(out.str() == (isSeparate ? "" : first) + "[Info] [C] three\n");
            }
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
