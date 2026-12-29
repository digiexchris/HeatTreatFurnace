#ifndef HEATTREATFURNACE_SENSORS_THERMOCOUPLE_CHIPS_HPP
#define HEATTREATFURNACE_SENSORS_THERMOCOUPLE_CHIPS_HPP

#include "Control/ControlTypes.hpp"
#include "Sensors/SensorConfig.hpp"

#include <etl/array.h>
#include <etl/span.h>

#include <cstdint>

namespace HeatTreatFurnace::Sensors
{
    /// What a chip sent
    struct Sample
    {
        float temp = 0.0F;
        float boardTemp = 0.0F;
        bool isValid = false;
        Control::SensorError error = Control::SensorError::None;
    };

    inline constexpr std::size_t MAX31855_SIZE = 4U;
    inline constexpr std::size_t MAX31856_REGISTERS = 16U;
    inline constexpr std::size_t MAX31856_SETTINGS = 10U; ///< The first registers, which can be written
    using Max31855Data = etl::array<std::uint8_t, MAX31855_SIZE>;
    using Max31856Data = etl::array<std::uint8_t, MAX31856_REGISTERS>;
    using Max31856Settings = etl::array<std::uint8_t, MAX31856_SETTINGS>;

    /// How many microvolts per C the chip assumes. It's made for one type, and none is made for type B
    [[nodiscard]] double GetMax31855Gain(ThermocoupleType aType);

    /**
     * @brief Decode a MAX31855, and correct its temperature
     *
     * The chip assumes that a thermocouple's voltage rises in a straight line. Its datasheet says to correct for that: a
     * type K reads 16 C low at 1200 C.
     *
     * All zeros is a dead chip. It would also mean exactly 0 C at both ends, which isn't worth trusting it for.
     */
    [[nodiscard]] Sample DecodeMax31855(const Max31855Data& someData, ThermocoupleType aType);

    /// Everything the chip needs to run. It corrects its own temperature
    [[nodiscard]] Max31856Settings GetMax31856Settings(const SensorConfig& aConfig);

    /// The first setting, but with measuring stopped, which it must be to change the others
    [[nodiscard]] std::uint8_t GetMax31856Stopped(const SensorConfig& aConfig);

    /// False if the settings aren't as they were left: the chip has restarted, is missing, or is another type
    [[nodiscard]] bool HasMax31856Settings(const Max31856Data& someData, const Max31856Settings& someSettings);

    /// Type B can't measure a cold furnace. The chip then sends the lowest it can, which isn't an error
    [[nodiscard]] Sample DecodeMax31856(const Max31856Data& someData, ThermocoupleType aType);
}

#endif // HEATTREATFURNACE_SENSORS_THERMOCOUPLE_CHIPS_HPP
