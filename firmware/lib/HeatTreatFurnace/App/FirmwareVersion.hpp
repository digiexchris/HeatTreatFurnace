#ifndef HEATTREATFURNACE_APP_FIRMWARE_VERSION_HPP
#define HEATTREATFURNACE_APP_FIRMWARE_VERSION_HPP

namespace HeatTreatFurnace::App
{
    /// The git tag and commit this was built from, such as "1.2.0" or "1.2.0-3-gabc1234-modified". See FirmwareVersion.cmake
    [[nodiscard]] const char* GetFirmwareVersion();
}

#endif // HEATTREATFURNACE_APP_FIRMWARE_VERSION_HPP
