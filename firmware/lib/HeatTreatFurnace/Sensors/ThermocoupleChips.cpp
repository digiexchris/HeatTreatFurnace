#include "Sensors/ThermocoupleChips.hpp"

#include "Sensors/ThermocoupleCurve.hpp"
#include "Text/Counting.hpp"

namespace HeatTreatFurnace::Sensors
{
    using Control::SensorError;

    namespace
    {
        /// Join bytes, highest first
        [[nodiscard]] std::uint32_t Join(const etl::span<const std::uint8_t>& someBytes)
        {
            std::uint32_t value = 0U;
            for (const std::uint8_t byte : someBytes)
            {
                value = (value << 8U) | static_cast<std::uint32_t>(byte);
            }
            return value;
        }

        /// A two's complement number in the lowest bits
        [[nodiscard]] double ToSigned(std::uint32_t aValue, std::uint32_t aBitCount)
        {
            const std::uint32_t range = static_cast<std::uint32_t>(1U) << aBitCount;
            const std::uint32_t value = aValue % range;
            const bool isNegative = value >= (range / 2U);
            return static_cast<double>(value) - (isNegative ? static_cast<double>(range) : 0.0);
        }

        /// What a MAX31856 needs to know about a thermocouple type. The range is from Table 1 of its datasheet
        struct Max31856Type
        {
            std::uint8_t code;
            double lowest;
            double highest;
        };

        [[nodiscard]] Max31856Type GetMax31856Type(ThermocoupleType aType)
        {
            Max31856Type type{0x03U, -200.0, 1372.0};
            switch (aType)
            {
            case ThermocoupleType::B:
                type = Max31856Type{0x00U, 250.0, 1820.0};
                break;
            case ThermocoupleType::E:
                type = Max31856Type{0x01U, -200.0, 1000.0};
                break;
            case ThermocoupleType::J:
                type = Max31856Type{0x02U, -210.0, 1200.0};
                break;
            case ThermocoupleType::N:
                type = Max31856Type{0x04U, -200.0, 1300.0};
                break;
            case ThermocoupleType::R:
                type = Max31856Type{0x05U, -50.0, 1768.0};
                break;
            case ThermocoupleType::S:
                type = Max31856Type{0x06U, -50.0, 1768.0};
                break;
            case ThermocoupleType::T:
                type = Max31856Type{0x07U, -200.0, 400.0};
                break;
            case ThermocoupleType::K:
            default:
                break;
            }
            return type;
        }

        /// A temperature limit: 16 bits of two's complement, in steps of 1/16 C
        [[nodiscard]] std::uint32_t ToMax31856Limit(double aTemp)
        {
            constexpr double STEPS = 16.0;
            constexpr double RANGE = 65536.0;
            return static_cast<std::uint32_t>((aTemp * STEPS) + ((aTemp < 0.0) ? RANGE : 0.0));
        }
    }

    double GetMax31855Gain(ThermocoupleType aType)
    {
        double gain = 41.276;
        switch (aType)
        {
        case ThermocoupleType::J:
            gain = 57.953;
            break;
        case ThermocoupleType::N:
            gain = 36.256;
            break;
        case ThermocoupleType::R:
            gain = 10.506;
            break;
        case ThermocoupleType::S:
            gain = 9.587;
            break;
        case ThermocoupleType::T:
            gain = 52.18;
            break;
        case ThermocoupleType::E:
            gain = 76.373;
            break;
        case ThermocoupleType::B:
        case ThermocoupleType::K:
        default:
            break;
        }
        return gain;
    }

    Sample DecodeMax31855(const Max31855Data& someData, ThermocoupleType aType)
    {
        constexpr std::uint32_t OPEN = 0x1U;
        constexpr std::uint32_t SHORT_TO_GROUND = 0x2U;
        constexpr std::uint32_t SHORT_TO_SUPPLY = 0x4U;
        constexpr std::uint32_t ANY_FAULT = 0x10000U;
        constexpr std::uint32_t ALWAYS_ZERO = 0x20008U; ///< All ones is a missing chip
        constexpr std::uint32_t ALL_FAULTS = OPEN | SHORT_TO_GROUND | SHORT_TO_SUPPLY | ANY_FAULT;
        constexpr double MICROVOLTS = 1000.0; ///< Per millivolt

        const std::uint32_t frame = Join(etl::span<const std::uint8_t>(someData));
        Sample sample;

        if ((frame != 0U) && ((frame & ALWAYS_ZERO) == 0U))
        {
            const double linearTemp = ToSigned(frame >> 18U, 14U) * 0.25;
            const double boardTemp = ToSigned(frame >> 4U, 12U) * 0.0625;
            const double measured = (linearTemp - boardTemp) * GetMax31855Gain(aType) / MICROVOLTS;
            sample.boardTemp = static_cast<float>(boardTemp);
            sample.temp = static_cast<float>(ToTemperature(aType, measured + ToMillivolts(aType, boardTemp)));
            sample.isValid = (frame & ALL_FAULTS) == 0U;

            if ((frame & OPEN) != 0U)
            {
                sample.error = SensorError::OpenCircuit;
            }
            else if ((frame & SHORT_TO_GROUND) != 0U)
            {
                sample.error = SensorError::ShortToGround;
            }
            else if ((frame & SHORT_TO_SUPPLY) != 0U)
            {
                sample.error = SensorError::ShortToSupply;
            }
            else
            {
                // Working, or a fault with no reason given
            }
        }

        return sample;
    }

    std::uint8_t GetMax31856Stopped(const SensorConfig& aConfig)
    {
        constexpr std::uint8_t CHECK_OPEN_CIRCUIT = 0x10U; ///< Every 16 measurements. For up to 5000 ohms of thermocouple
        constexpr std::uint8_t CHECK_AND_FILTER_50_HZ = 0x11U;
        return aConfig.isMains50Hz ? CHECK_AND_FILTER_50_HZ : CHECK_OPEN_CIRCUIT;
    }

    Max31856Settings GetMax31856Settings(const SensorConfig& aConfig)
    {
        constexpr std::uint32_t MEASURE_ALWAYS = 0x80U;
        const std::uint32_t averaging = static_cast<std::uint32_t>(aConfig.averaging) << 4U;
        const Max31856Type type = GetMax31856Type(aConfig.type);
        const std::uint32_t code = static_cast<std::uint32_t>(type.code);
        const std::uint32_t highest = ToMax31856Limit(type.highest);
        const std::uint32_t lowest = ToMax31856Limit(type.lowest);
        const std::uint32_t stopped = static_cast<std::uint32_t>(GetMax31856Stopped(aConfig));

        // Some MAX31856s start with their temperature limits at zero instead of the datasheet's values, and report an error at
        // any temperature until they're set. So every limit is always sent: the board's at the ends of the scale, and the
        // thermocouple's at the ends of its type's range.
        // In order after the first two: report every fault, the board's highest and lowest, the thermocouple's highest and
        // lowest, and no change to the board temperature
        return Max31856Settings{{static_cast<std::uint8_t>(MEASURE_ALWAYS | stopped),
                                 static_cast<std::uint8_t>(averaging | code),
                                 0x00U, 0x7FU, 0xC0U,
                                 static_cast<std::uint8_t>(highest >> 8U), static_cast<std::uint8_t>(highest % 256U),
                                 static_cast<std::uint8_t>(lowest >> 8U), static_cast<std::uint8_t>(lowest % 256U),
                                 0x00U}};
    }

    bool HasMax31856Settings(const Max31856Data& someData, const Max31856Settings& someSettings)
    {
        constexpr std::size_t FAULT_MASK = 2U;
        constexpr std::uint32_t USED_MASK_BITS = 0x3FU; ///< The rest may read as anything
        constexpr std::uint32_t ALL_BITS = 0xFFU;
        bool isSame = true;
        std::size_t index = 0U;
        for (const std::uint8_t expected : someSettings)
        {
            const std::uint32_t used = (index == FAULT_MASK) ? USED_MASK_BITS : ALL_BITS;
            const std::uint32_t found = static_cast<std::uint32_t>(someData.at(index)) & used;
            isSame = isSame && (found == static_cast<std::uint32_t>(expected));
            index = Text::Next(index);
        }
        return isSame;
    }

    Sample DecodeMax31856(const Max31856Data& someData, ThermocoupleType aType)
    {
        constexpr std::size_t BOARD_TEMP = 10U;
        constexpr std::size_t TEMP = 12U;
        constexpr std::size_t STATUS = 15U;
        constexpr std::uint32_t OPEN = 0x01U;
        /// Out of range, a wrong voltage, which also stops it measuring, or open. The rest are the limits, which are at the
        /// ends of the range, so they add nothing
        constexpr std::uint32_t FAULTS = 0xC3U;
        constexpr std::uint32_t TYPE_B_FAULTS = 0x83U; ///< Not the thermocouple's range, which a cold one is below

        const etl::span<const std::uint8_t> data(someData);
        const std::uint32_t status = static_cast<std::uint32_t>(someData.at(STATUS));
        Sample sample;
        sample.boardTemp = static_cast<float>(ToSigned(Join(data.subspan(BOARD_TEMP, 2U)) >> 2U, 14U) * 0.015625);
        sample.temp = static_cast<float>(ToSigned(Join(data.subspan(TEMP, 3U)) >> 5U, 19U) * 0.0078125);
        sample.isValid = (status & ((aType == ThermocoupleType::B) ? TYPE_B_FAULTS : FAULTS)) == 0U;
        sample.error = ((status & OPEN) != 0U) ? SensorError::OpenCircuit : SensorError::None;
        return sample;
    }
}
