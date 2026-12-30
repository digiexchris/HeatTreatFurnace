#ifndef HEATTREATFURNACE_SENSORS_THERMOCOUPLE_HPP
#define HEATTREATFURNACE_SENSORS_THERMOCOUPLE_HPP

#include "Control/ControlTypes.hpp"
#include "Sensors/ISpiDevice.hpp"
#include "Sensors/SensorConfig.hpp"
#include "Sensors/ThermocoupleChips.hpp"

#include <cstdint>

namespace HeatTreatFurnace::Sensors
{
    /**
     * @brief Reads one thermocouple through a MAX31855 or MAX31856
     *
     * Call Update every control cycle, which makes one transfer at most, and copy the results to Control::Readings. A bad reading is never passed on as a
     * temperature: the last good one stays, and its age grows.
     *
     * If a MAX31856 loses its settings, such as after a dip in its supply, they are sent again. Until it answers properly the
     * age keeps growing, so a missing chip becomes a stale reading.
     */
    class Thermocouple
    {
    public:
        explicit Thermocouple(ISpiDevice& aDevice);

        /// Start the chip, or restart it with new settings. The last temperature stays until the next one
        void Configure(const SensorConfig& aConfig);

        void Update(Control::Millis anElapsed);

        /// False until the chip has answered once, well or badly. Wait for this before starting the control loop
        [[nodiscard]] bool HasAnswered() const;

        [[nodiscard]] float GetTemp() const;
        [[nodiscard]] float GetBoardTemp() const;
        [[nodiscard]] Control::Millis GetAge() const;
        /// False if the latest attempt to read it failed. True while waiting for a chip to start, which isn't an attempt
        [[nodiscard]] bool IsValid() const;
        [[nodiscard]] Control::SensorError GetError() const;

    private:
        enum class Step : std::uint8_t
        {
            Stop,
            Send,
            Start,
            Read
        };

        void PrivRead();
        [[nodiscard]] Sample PrivReadMax31855();
        [[nodiscard]] Sample PrivReadMax31856();
        [[nodiscard]] bool PrivStop();
        [[nodiscard]] bool PrivSend();
        [[nodiscard]] bool PrivStart();
        void PrivWait(Step aNextStep, Control::Millis aTime);

        ISpiDevice& myDevice;
        SensorConfig myConfig;
        Sample mySample; ///< The last good temperatures, and how the latest attempt went
        Control::Millis myAge{0};
        Control::Millis myWait{0};
        Step myStep = Step::Read;
        bool myIsStarting = true; ///< With new settings, which doesn't count towards the age
        bool myHasAnswered = false;
    };
}

#endif // HEATTREATFURNACE_SENSORS_THERMOCOUPLE_HPP
