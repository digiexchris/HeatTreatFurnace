#pragma once

#include "Sensors/SensorConfig.hpp"

#include <cstdint>

namespace FurnaceBench
{
    using HeatTreatFurnace::Sensors::SensorChip;
    using HeatTreatFurnace::Sensors::ThermocoupleType;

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

    /// What a MAX31855 reports for a real temperature, with the type it's made for. It assumes a straight line, so a type K is
    /// wrong by up to 30 C. There's none for type B
    [[nodiscard]] double ToMax31855Temp(ThermocoupleType aType, double aProbeTemp, double aChipTemp);

    /// The 32 bits it sends for the temperature it reports, first bit in the highest position
    [[nodiscard]] std::uint32_t EncodeMax31855(double aReportedTemp, double aChipTemp, ChipState aState);
}

