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

    /// The 32 bits a MAX31855K sends, first bit in the highest position
    [[nodiscard]] std::uint32_t EncodeMax31855(double aProbeTemp, double aChipTemp, ChipState aState);
}

