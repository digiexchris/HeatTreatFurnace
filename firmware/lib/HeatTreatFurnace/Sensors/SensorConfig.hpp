#ifndef HEATTREATFURNACE_SENSORS_SENSOR_CONFIG_HPP
#define HEATTREATFURNACE_SENSORS_SENSOR_CONFIG_HPP

#include <chrono>
#include <cstdint>

namespace HeatTreatFurnace::Sensors
{
    /// The numbers are the ones in the preferences
    enum class SensorChip : std::uint8_t
    {
        Max31855 = 0U,
        Max31856 = 1U
    };

    /// The numbers are the ones in the preferences
    enum class ThermocoupleType : std::uint8_t
    {
        K = 0U,
        J = 1U,
        N = 2U,
        R = 3U,
        S = 4U,
        T = 5U,
        E = 6U,
        B = 7U ///< Can't measure a cold furnace, and there's no MAX31855 for it
    };

    /// Measurements the MAX31856 averages for each reading. The MAX31855 can't
    enum class Averaging : std::uint8_t
    {
        One = 0U,
        Two = 1U,
        Four = 2U
    };

    /// One thermocouple and its chip
    struct SensorConfig
    {
        std::chrono::milliseconds faultWindow{10000};
        std::uint32_t faultLimit = 5U; ///< Bad readings within the window before a fault, up to FaultCounter::MAX_LIMIT
        float offset = 0.0F; ///< Added to the reading, in C
        SensorChip chip = SensorChip::Max31855;
        ThermocoupleType type = ThermocoupleType::K;
        Averaging averaging = Averaging::One;
        bool isMains50Hz = false; ///< Which mains noise the MAX31856 filters out. The MAX31855 can't choose
    };
}

#endif // HEATTREATFURNACE_SENSORS_SENSOR_CONFIG_HPP
