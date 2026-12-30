#pragma once

#include "FurnaceBench/Max31855.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace FurnaceBench
{
    /// What a MAX31856 is connected to
    struct Max31856Inputs
    {
        double probeTemp = 20.0;
        double boardTemp = 20.0;
        ThermocoupleType type = ThermocoupleType::K; ///< Of the thermocouple, whatever the chip is told
        ChipState state = ChipState::Ok;
        std::uint32_t supplyDips = 0U; ///< It loses its settings whenever this changes
    };

    /**
     * @brief The registers of a MAX31856, and what they do
     *
     * It measures only when told to, corrects for the type it's told, and holds the temperature at the ends of that type's
     * range. A wrong voltage stops it measuring. It powers up with its temperature limits at zero, as some chips do, although
     * the datasheet says they start at the ends of the scale.
     */
    class Max31856
    {
    public:
        static constexpr std::size_t REGISTERS = 16U;

        Max31856();

        void SetInputs(const Max31856Inputs& someInputs);

        /// One transfer from the controller. Only a write changes anything
        void Receive(const std::uint8_t* someBytes, std::size_t aCount);

        /// What it sends if the next transfer reads from register 0. The first byte goes out while the address comes in
        [[nodiscard]] std::array<std::uint8_t, REGISTERS + 1U> GetAnswer();

    private:
        void PrivMeasure();
        void PrivPowerUp();

        std::array<std::uint8_t, REGISTERS> myRegisters{};
        Max31856Inputs myInputs;
    };
}
