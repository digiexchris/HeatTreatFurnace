# Writes the firmware's version, from the latest git tag and the commit, into a source file. Run at every build, so that it's
# never out of date. The file only changes when the version does
#   cmake -DSOURCE_DIR=<repository> -DOUTPUT=<file.cpp> -P FirmwareVersion.cmake

execute_process(
        COMMAND git -c safe.directory=* describe --tags --always --dirty=-modified --match "v[0-9]*"
        WORKING_DIRECTORY ${SOURCE_DIR}
        OUTPUT_VARIABLE VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)

if(VERSION MATCHES "^v[0-9]")
    string(SUBSTRING "${VERSION}" 1 -1 VERSION)
elseif(VERSION)
    # No release has been tagged yet
    set(VERSION "dev-${VERSION}")
else()
    set(VERSION "unknown")
endif()

file(CONFIGURE OUTPUT "${OUTPUT}" @ONLY CONTENT [[#include "App/FirmwareVersion.hpp"

namespace HeatTreatFurnace::App
{
    const char* GetFirmwareVersion()
    {
        return "@VERSION@";
    }
}
]])
