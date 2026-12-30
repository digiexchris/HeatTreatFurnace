#include "FurnaceBench/Max31856.hpp"

#include "Sensors/ThermocoupleCurve.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace FurnaceBench
{
    namespace
    {
        struct TypeRange
        {
            ThermocoupleType type;
            double lowest;
            double highest;
        };

        /// In the order of the chip's own codes
        constexpr std::array<TypeRange, 8> TYPES{{
            {ThermocoupleType::B, 250.0, 1820.0},
            {ThermocoupleType::E, -200.0, 1000.0},
            {ThermocoupleType::J, -210.0, 1200.0},
            {ThermocoupleType::K, -200.0, 1372.0},
            {ThermocoupleType::N, -200.0, 1300.0},
            {ThermocoupleType::R, -50.0, 1768.0},
            {ThermocoupleType::S, -50.0, 1768.0},
            {ThermocoupleType::T, -200.0, 400.0},
        }};

        /// NIST's type B equation, highest power first. The library has no use for it
        double ToTypeBMillivolts(double aTemp)
        {
            constexpr std::array<double, 7> COOL{0.629903470940e-18, -0.169445292400e-14, 0.156682919010e-11, -0.132579316360e-08,
                                                 0.590404211710e-05, -0.246508183460e-03, 0.0};
            constexpr std::array<double, 9> HOT{-0.937913302890e-24, 0.989756408210e-20, -0.445154310330e-16, 0.111097940130e-12,
                                                -0.168353448640e-09, 0.157852801640e-06, -0.848851047850e-04, 0.285717474700e-01,
                                                -0.389381686210e+01};
            const double temp = std::clamp(aTemp, 0.0, 1820.0);
            const auto evaluate = [temp](const auto& someTerms)
            {
                double sum = 0.0;
                for (const double term : someTerms)
                {
                    sum = sum * temp + term;
                }
                return sum;
            };
            return temp <= 630.615 ? evaluate(COOL) : evaluate(HOT);
        }

        double GetMillivolts(ThermocoupleType aType, double aTemp)
        {
            return aType == ThermocoupleType::B ? ToTypeBMillivolts(aTemp) : HeatTreatFurnace::Sensors::ToMillivolts(aType, aTemp);
        }

        /// The temperature within the chip's range that gives this voltage. Type B's curve only rises above 21 C, and its range does
        double GetTemperature(const TypeRange& aRange, double aMillivolts)
        {
            double low = aRange.lowest;
            double high = aRange.highest;
            while (high - low > 0.004)
            {
                const double middle = (low + high) / 2.0;
                (GetMillivolts(aRange.type, middle) < aMillivolts ? low : high) = middle;
            }
            return (low + high) / 2.0;
        }

        std::uint32_t Encode(double aTemp, double aStepsPerDegree)
        {
            return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(aTemp * aStepsPerDegree)));
        }
    }

    Max31856::Max31856()
    {
        PrivPowerUp();
    }

    void Max31856::PrivPowerUp()
    {
        myRegisters.fill(0U);
        myRegisters[1] = 0x03U;
        myRegisters[2] = 0xFFU;
        myRegisters[3] = 0x7FU;
        myRegisters[4] = 0xC0U;
    }

    void Max31856::SetInputs(const Max31856Inputs& someInputs)
    {
        const bool hasDipped = someInputs.supplyDips != myInputs.supplyDips;
        myInputs = someInputs;
        if (hasDipped)
        {
            PrivPowerUp();
        }
    }

    void Max31856::Receive(const std::uint8_t* someBytes, std::size_t aCount)
    {
        constexpr std::size_t WRITABLE = 12U; // The settings, and the board temperature
        const bool isAnswering = myInputs.state != ChipState::Dead && myInputs.state != ChipState::Missing;
        if (aCount == 0U || !isAnswering || (someBytes[0] & 0x80U) == 0U)
        {
            return;
        }
        std::size_t address = someBytes[0] & 0x7FU;
        for (std::size_t i = 1U; i < aCount && address < WRITABLE; ++i, ++address)
        {
            myRegisters[address] = someBytes[i];
        }
    }

    std::array<std::uint8_t, Max31856::REGISTERS + 1U> Max31856::GetAnswer()
    {
        std::array<std::uint8_t, REGISTERS + 1U> answer{};
        if (myInputs.state == ChipState::Dead)
        {
            return answer;
        }
        answer.fill(0xFFU);
        if (myInputs.state != ChipState::Missing)
        {
            PrivMeasure();
            std::copy(myRegisters.begin(), myRegisters.end(), std::next(answer.begin()));
        }
        return answer;
    }

    void Max31856::PrivMeasure()
    {
        constexpr std::uint8_t OPEN = 0x01U;
        constexpr std::uint8_t WRONG_VOLTAGE = 0x02U;
        constexpr std::uint8_t LOW = 0x04U;
        constexpr std::uint8_t HIGH = 0x08U;
        constexpr std::uint8_t BOARD_LOW = 0x10U;
        constexpr std::uint8_t BOARD_HIGH = 0x20U;
        constexpr std::uint8_t RANGE = 0x40U;
        const bool isMeasuring = (myRegisters[0] & 0x80U) != 0U;
        const bool isCheckingOpen = (myRegisters[0] & 0x30U) != 0U;
        std::uint8_t& status = myRegisters[15];

        if (!isMeasuring)
        {
            return;
        }
        if (myInputs.state == ChipState::ShortToGround || myInputs.state == ChipState::ShortToSupply)
        {
            status = WRONG_VOLTAGE;
            return;
        }

        // An open thermocouple floats, so with the check off it looks like a cold one
        const bool isOpen = myInputs.state == ChipState::Open;
        const double board = std::clamp(myInputs.boardTemp, -64.0, 127.98);
        const TypeRange& range = TYPES[myRegisters[1] & 0x07U];
        const double probe = isOpen ? board : myInputs.probeTemp;
        const double millivolts = GetMillivolts(myInputs.type, probe) - GetMillivolts(myInputs.type, board) + GetMillivolts(range.type, board);
        const double temp = range.type == myInputs.type ? std::clamp(probe, range.lowest, range.highest) : GetTemperature(range, millivolts);
        const bool isInRange = range.type == myInputs.type
                                   ? probe == temp
                                   : millivolts >= GetMillivolts(range.type, range.lowest) && millivolts <= GetMillivolts(range.type, range.highest);

        const std::uint32_t boardBits = Encode(board, 64.0) << 2U;
        const std::uint32_t tempBits = Encode(temp, 128.0) << 5U;
        myRegisters[10] = static_cast<std::uint8_t>(boardBits >> 8U);
        myRegisters[11] = static_cast<std::uint8_t>(boardBits);
        myRegisters[12] = static_cast<std::uint8_t>(tempBits >> 16U);
        myRegisters[13] = static_cast<std::uint8_t>(tempBits >> 8U);
        myRegisters[14] = static_cast<std::uint8_t>(tempBits);

        const auto getLimit = [this](std::size_t anIndex)
        { return static_cast<std::int16_t>((myRegisters[anIndex] << 8U) | myRegisters[anIndex + 1U]) / 16.0; };
        unsigned found = isOpen && isCheckingOpen ? OPEN : 0U;
        found |= isInRange ? 0U : RANGE;
        found |= temp > getLimit(5U) ? HIGH : 0U;
        found |= temp < getLimit(7U) ? LOW : 0U;
        found |= board > static_cast<std::int8_t>(myRegisters[3]) ? BOARD_HIGH : 0U;
        found |= board < static_cast<std::int8_t>(myRegisters[4]) ? BOARD_LOW : 0U;
        status = static_cast<std::uint8_t>(found);
    }
}
