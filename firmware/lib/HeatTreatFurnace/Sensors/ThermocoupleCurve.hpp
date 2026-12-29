#ifndef HEATTREATFURNACE_SENSORS_THERMOCOUPLE_CURVE_HPP
#define HEATTREATFURNACE_SENSORS_THERMOCOUPLE_CURVE_HPP

#include "Sensors/SensorConfig.hpp"

namespace HeatTreatFurnace::Sensors
{
    /// What a thermocouple gives with its other end at 0 C, from NIST's ITS-90 tables. Held at the ends of its range,
    /// and at the hottest if it isn't a number.
    /// Not for type B, which only the MAX31856 supports, and that corrects its own temperature
    [[nodiscard]] double ToMillivolts(ThermocoupleType aType, double aTemp);

    /// The opposite of ToMillivolts
    [[nodiscard]] double ToTemperature(ThermocoupleType aType, double aMillivolts);

    /// The hottest it's normally used at, in C
    [[nodiscard]] float GetMaxTemp(ThermocoupleType aType);
}

#endif // HEATTREATFURNACE_SENSORS_THERMOCOUPLE_CURVE_HPP
