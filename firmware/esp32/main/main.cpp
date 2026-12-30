#include "Main.hpp"

#include "App/FirmwareVersion.hpp"
#include "ContactInputs.hpp"
#include "CurrentSensor.hpp"
#include "EspLogBackend.hpp"
#include "LittleFsFileStore.hpp"
#include "Log/LogService.hpp"
#include "SsrDriver.hpp"

#include <driver/gpio.h>
#include <esp_err.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include <array>

namespace
{
    constexpr std::array<gpio_num_t, 4U> OUTPUTS{
        static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_SSR), static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_K1),
        static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_K2_TRIP), static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_WATCHDOG)};

    /// Restarts the ESP32 if an output can't be set up. Does the same as ESP_ERROR_CHECK, which breaks MISRA rules
    void Require(esp_err_t anError)
    {
        if (anError != ESP_OK)
        {
            esp_system_abort(esp_err_to_name(anError));
        }
    }

    /// Every output off. The K2 trip relay is off too, so K2 can't close until the control loop finds no fault
    void SwitchOutputsOff()
    {
        for (const gpio_num_t pin : OUTPUTS)
        {
            Require(gpio_set_level(pin, 0UL)); // Before it becomes an output
            Require(gpio_set_direction(pin, GPIO_MODE_OUTPUT));
        }
    }
}

extern "C" void app_main()
{
    SwitchOutputsOff();

    using HeatTreatFurnace::Log::LogLevel;
    Esp32::EspLogBackend logBackend(LogLevel::Info);
    HeatTreatFurnace::Log::LogService logger(&logBackend);
    logger.Log(LogLevel::Info, "Main", "Firmware {}", HeatTreatFurnace::App::GetFirmwareVersion());

    Esp32::LittleFsFileStore files(logger);
    if (files.Mount())
    {
        const HeatTreatFurnace::Storage::Space space = files.GetSpace();
        logger.Log(LogLevel::Info, "Main", "Storage has {} of {} KB free", space.free / 1024U, space.total / 1024U);
    }

    // In this task's stack, which is internal RAM, as their interrupts need
    Esp32::CurrentSensor current(static_cast<std::uint8_t>(CONFIG_FURNACE_PIN_CURRENT), static_cast<std::int32_t>(CONFIG_FURNACE_CURRENT_MICROVOLTS_PER_AMP),
                                 static_cast<std::int32_t>(CONFIG_FURNACE_CURRENT_MIDDLE));
    Esp32::SsrDriver ssr(static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_SSR), current);
    Esp32::ContactInputs contacts({static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_K1_FEEDBACK), static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_K2_FEEDBACK),
                                   static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_WATCHDOG_LATCH), static_cast<gpio_num_t>(CONFIG_FURNACE_PIN_LID)});
    Require(current.Start());
    Require(ssr.Start());
    Require(contacts.Start());
    logger.Log(LogLevel::Info, "Main", "The SSR's timer, current sensor, and contact inputs are running");

    vTaskSuspend(nullptr); // Never returns, because everything above has to outlive this function
}
