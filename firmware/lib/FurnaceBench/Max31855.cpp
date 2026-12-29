#include "FurnaceBench/Max31855.hpp"

#include "Sensors/ThermocoupleChips.hpp"
#include "Sensors/ThermocoupleCurve.hpp"

#include <algorithm>
#include <cmath>

namespace FurnaceBench
{
    double ToMax31855Temp(double aProbeTemp, double aChipTemp)
    {
        using namespace HeatTreatFurnace::Sensors;
        constexpr ThermocoupleType TYPE = ThermocoupleType::K;
        const double millivolts = ToMillivolts(TYPE, aProbeTemp) - ToMillivolts(TYPE, aChipTemp);
        return aChipTemp + (millivolts * 1000.0 / GetMax31855Gain(TYPE));
    }

    std::uint32_t EncodeMax31855(double aReportedTemp, double aChipTemp, ChipState aState)
    {
        if (aState == ChipState::Dead)
        {
            return 0U;
        }
        if (aState == ChipState::Missing)
        {
            return 0xFFFFFFFFU;
        }

        // The chip's ranges: 14 bits of 0.25 C from -200 to 1350, and 12 bits of 0.0625 C from -55 to 125
        const auto probe = static_cast<std::int32_t>(std::lround(std::clamp(aReportedTemp, -200.0, 1350.0) * 4.0));
        const auto chip = static_cast<std::int32_t>(std::lround(std::clamp(aChipTemp, -55.0, 125.0) * 16.0));

        std::uint32_t fault = 0U;
        switch (aState)
        {
            case ChipState::Open: fault = 0x1U; break;
            case ChipState::ShortToGround: fault = 0x2U; break;
            case ChipState::ShortToSupply: fault = 0x4U; break;
            default: break;
        }
        const std::uint32_t summary = (fault != 0U) ? 0x10000U : 0U;
        return ((static_cast<std::uint32_t>(probe) & 0x3FFFU) << 18U) | summary | ((static_cast<std::uint32_t>(chip) & 0xFFFU) << 4U) | fault;
    }
}
