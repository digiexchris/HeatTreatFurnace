#pragma once

#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>
#include "Log/LogBackend.hpp"
#include "Log/LogLevel.hpp"
using namespace HeatTreatFurnace::Log;
class MockLogBackend : public HeatTreatFurnace::Log::LogBackend {

public:
    MockLogBackend(LogLevel aMinLogLevel) : LogBackend(aMinLogLevel) {}
    MAKE_MOCK3(WriteLog, void(LogLevel, etl::string_view, etl::string_view), override);
};

