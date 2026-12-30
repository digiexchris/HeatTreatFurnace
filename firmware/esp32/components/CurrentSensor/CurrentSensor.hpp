#ifndef ESP32_CURRENT_SENSOR_HPP
#define ESP32_CURRENT_SENSOR_HPP

#include "Control/ControlTypes.hpp"
#include "Sensors/CurrentSampler.hpp"

#include <esp_adc/adc_continuous.h>
#include <esp_err.h>
#include <etl/singleton_base.h>
#include <freertos/FreeRTOS.h>

namespace Esp32
{
    /**
     * @brief Samples the current transformer's signal with ADC1, all the time, whatever the control loop is doing
     *
     * Its interrupt has to run while the flash is being written, so the object must be in internal RAM. There can only be one.
     */
    class CurrentSensor : public etl::singleton_base<CurrentSensor> // How its interrupt finds it
    {
    public:
        /// @param aPin GPIO 1 to 10
        /// @param aMicrovoltsPerAmp What the transformer and its resistor give
        /// @param aMiddle The signal's voltage at no current, in millivolts
        CurrentSensor(std::uint8_t aPin, std::int32_t aMicrovoltsPerAmp, std::int32_t aMiddle);

        [[nodiscard]] esp_err_t Start();

        /// Measure the 2 mains cycles that end now. Safe in an interrupt
        void Request(bool anIsOn);

        /// Fill in the currents, the mains cycle, and the SSR's checks. Call from one task only
        void Read(HeatTreatFurnace::Control::Readings& aReadings);

    private:
        static bool PrivOnSamples(adc_continuous_handle_t, const adc_continuous_evt_data_t* anEvent, void*);
        [[nodiscard]] esp_err_t PrivCalibrate();

        portMUX_TYPE myLock = portMUX_INITIALIZER_UNLOCKED; ///< Keeps the interrupts out of mySampler
        HeatTreatFurnace::Sensors::CurrentSampler mySampler;
        std::uint8_t myChannel; ///< Of ADC1
        float myMicrovoltsPerAmp;
        float myMiddle; ///< In millivolts
        float myStep = 0.0F; ///< Of the converter, in millivolts
        float myOffset = 0.0F; ///< The voltage its line would give at step 0, in millivolts
    };
}

#endif // ESP32_CURRENT_SENSOR_HPP
