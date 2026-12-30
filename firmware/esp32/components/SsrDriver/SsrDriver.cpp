#include "SsrDriver.hpp"

#include <driver/gpio.h>

#include <algorithm>

namespace Esp32
{
    namespace
    {
        using HeatTreatFurnace::Control::Micros;
        using HeatTreatFurnace::Control::SsrCommand;
        using HeatTreatFurnace::Control::SsrMode;
        using HeatTreatFurnace::Control::SsrStatus;
        using HeatTreatFurnace::Control::SsrTimer;

        constexpr std::uint32_t OFF = 0U;
        constexpr std::uint32_t ON = 1U;
    }

    SsrDriver::SsrDriver(gpio_num_t aPin, CurrentSensor& aSensor)
        : etl::singleton_base<SsrDriver>(*this),
          mySensor(aSensor),
          myPin(aPin)
    {
    }

    esp_err_t SsrDriver::Start()
    {
        constexpr std::uint32_t MICROSECONDS = 1000000U; // Ticks in a second
        constexpr std::int32_t HIGHEST_PRIORITY = 3; // That C++ can use, so other drivers can't delay it

        esp_err_t error = gpio_set_level(myPin, OFF);
        if (error == ESP_OK)
        {
            error = gpio_set_direction(myPin, GPIO_MODE_OUTPUT);
        }
        if (error == ESP_OK)
        {
            gptimer_config_t config{};
            config.clk_src = GPTIMER_CLK_SRC_DEFAULT;
            config.direction = GPTIMER_COUNT_UP;
            config.resolution_hz = MICROSECONDS;
            config.intr_priority = HIGHEST_PRIORITY;
            error = gptimer_new_timer(&config, &myTimer);
        }
        if (error == ESP_OK)
        {
            gptimer_event_callbacks_t callbacks{};
            callbacks.on_alarm = &SsrDriver::PrivOnAlarm;
            error = gptimer_register_event_callbacks(myTimer, &callbacks, nullptr);
        }
        if (error == ESP_OK)
        {
            error = gptimer_enable(myTimer);
        }
        if (error == ESP_OK)
        {
            error = gptimer_start(myTimer);
        }

        return error;
    }

    void SsrDriver::Set(const SsrCommand& aCommand)
    {
        portENTER_CRITICAL(&myLock);
        if (aCommand.mode == SsrMode::Off)
        {
            static_cast<void>(gpio_set_level(myPin, OFF));
        }
        mySsr.Set(aCommand, PrivGetTime());
        const SsrTimer::Step step = PrivUpdate();
        portEXIT_CRITICAL(&myLock);
        PrivMeasure(step);
    }

    SsrStatus SsrDriver::GetStatus()
    {
        portENTER_CRITICAL(&myLock);
        const SsrStatus status = mySsr.GetStatus();
        portEXIT_CRITICAL(&myLock);
        return status;
    }

    bool SsrDriver::PrivOnAlarm(gptimer_handle_t, const gptimer_alarm_event_data_t*, void*)
    {
        if (is_valid()) // Or instance would throw, and that code is in flash
        {
            SsrDriver& driver = instance();
            portENTER_CRITICAL_ISR(&driver.myLock);
            const SsrTimer::Step step = driver.PrivUpdate();
            portEXIT_CRITICAL_ISR(&driver.myLock);
            driver.PrivMeasure(step);
        }
        return false;
    }

    SsrTimer::Step SsrDriver::PrivUpdate()
    {
        constexpr Micros SOONEST{20}; // An alarm set for a time that has just passed might never come
        const Micros now = PrivGetTime();
        const SsrTimer::Step step = mySsr.Update(now);
        static_cast<void>(gpio_set_level(myPin, step.isOn ? ON : OFF));

        const Micros next = std::max(step.next, now + SOONEST);
        gptimer_alarm_config_t alarm{};
        alarm.alarm_count = static_cast<std::uint64_t>(next.count());
        const esp_err_t error = gptimer_set_alarm_action(myTimer, &alarm);
        if (error != ESP_OK)
        {
            // Nothing would switch it off again
            static_cast<void>(gpio_set_level(myPin, OFF));
        }
        return step;
    }

    Micros SsrDriver::PrivGetTime() const
    {
        std::uint64_t count = 0U;
        static_cast<void>(gptimer_get_raw_count(myTimer, &count));
        return Micros{static_cast<std::int64_t>(count)};
    }

    void SsrDriver::PrivMeasure(const SsrTimer::Step& aStep)
    {
        if (aStep.isMeasurementDue)
        {
            mySensor.Request(aStep.isMeasurementOn);
        }
    }
}
