#pragma once

#include <cstdint>

namespace FurnaceBench
{
    /// What the thermocouple chip reports
    enum class ChipState : std::uint8_t
    {
        Ok,
        Open, ///< Broken thermocouple
        ShortToGround,
        ShortToSupply,
        Dead, ///< Sends all zeros, which is also a valid reading of exactly 0 C
        Missing ///< Unplugged, with the data line pulled high: all ones
    };

    /// What a MAX31855K reports for a real temperature. It assumes a straight line, so it's wrong by up to 30 C
    [[nodiscard]] double ToMax31855Temp(double aProbeTemp, double aChipTemp);

    /// The 32 bits it sends for the temperature it reports, first bit in the highest position
    [[nodiscard]] std::uint32_t EncodeMax31855(double aReportedTemp, double aChipTemp, ChipState aState);
}

