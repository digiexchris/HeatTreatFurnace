#ifndef ESP32_SSR_DRIVER_HPP
#define ESP32_SSR_DRIVER_HPP

#include "Control/SsrTimer.hpp"
#include "CurrentSensor.hpp"

#include <driver/gptimer.h>
#include <esp_err.h>
#include <etl/singleton_base.h>
#include <freertos/FreeRTOS.h>
#include <hal/gpio_types.h>

namespace Esp32
{
    /**
     * @brief Switches the SSR from a hardware timer's interrupt, so neither the control loop nor a flash write can delay it
     *
     * The interrupt has to run while the flash is being written, so the object must be in internal RAM. There can only be one.
     */
    class SsrDriver : public etl::singleton_base<SsrDriver> // How its interrupt finds it
    {
    public:
        SsrDriver(gpio_num_t aPin, CurrentSensor& aSensor);

        /// Its interrupt runs on the core that calls this
        [[nodiscard]] esp_err_t Start();

        /// Off switches the pin off before returning. Call only after Start
        void Set(const HeatTreatFurnace::Control::SsrCommand& aCommand);

        /// Without the currents and checks, which come from the current sensor
        [[nodiscard]] HeatTreatFurnace::Control::SsrStatus GetStatus();

    private:
        static bool PrivOnAlarm(gptimer_handle_t, const gptimer_alarm_event_data_t*, void*);
        /// Call with the lock held. Returns the step, because its measurement has to wait until the lock is released
        HeatTreatFurnace::Control::SsrTimer::Step PrivUpdate();
        [[nodiscard]] HeatTreatFurnace::Control::Micros PrivGetTime() const;
        void PrivMeasure(const HeatTreatFurnace::Control::SsrTimer::Step& aStep);

        portMUX_TYPE myLock = portMUX_INITIALIZER_UNLOCKED; ///< Keeps the interrupt out of mySsr
        HeatTreatFurnace::Control::SsrTimer mySsr;
        CurrentSensor& mySensor;
        gptimer_handle_t myTimer = nullptr;
        gpio_num_t myPin;
    };
}

#endif // ESP32_SSR_DRIVER_HPP
