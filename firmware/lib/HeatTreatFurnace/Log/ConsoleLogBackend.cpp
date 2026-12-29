#include "ConsoleLogBackend.hpp"

#include <iostream>

#include "LogBackend.hpp"

namespace HeatTreatFurnace::Log
{
    void ConsoleLogBackend::WriteLog(LogLevel aLevel, etl::string_view aDomain, etl::string_view aMessage)
    {
        if (ShouldLog(aLevel))
        {
            std::ostream& stream = (myUseStderrForErrors && ((aLevel == LogLevel::Error) || (aLevel == LogLevel::Warn)))
                                       ? std::cerr
                                       : std::cout;

            stream << "[" << ToString(aLevel) << "] [" << aDomain << "] " << aMessage << "\n";
        }
    }
} //namespace log
