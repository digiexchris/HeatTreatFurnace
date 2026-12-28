#include "App/FirmwareVersion.hpp"
#include "EspLogBackend.hpp"
#include "LittleFsFileStore.hpp"
#include "Log/LogService.hpp"

#include <driver/gpio.h>
#include <esp_err.h>
#include <sdkconfig.h>

namespace
{
    /// Every output off. The K2 trip relay is off too, so K2 can't close until the control loop finds no fault
    void SwitchOutputsOff()
    {
        for (const int number : {CONFIG_FURNACE_PIN_SSR, CONFIG_FURNACE_PIN_K1, CONFIG_FURNACE_PIN_K2_TRIP, CONFIG_FURNACE_PIN_WATCHDOG})
        {
            const auto pin = static_cast<gpio_num_t>(number);
            ESP_ERROR_CHECK(gpio_set_level(pin, 0)); // Before it becomes an output
            ESP_ERROR_CHECK(gpio_set_direction(pin, GPIO_MODE_OUTPUT));
        }
    }
}

extern "C" void app_main()
{
    SwitchOutputsOff();

    using HeatTreatFurnace::Log::LogLevel;
    static Esp32::EspLogBackend logBackend(LogLevel::Info);
    static HeatTreatFurnace::Log::LogService logger(&logBackend);
    logger.Log(LogLevel::Info, "Main", "Firmware {}", HeatTreatFurnace::App::GetFirmwareVersion());

    static Esp32::LittleFsFileStore files;
    if (files.Mount())
    {
        const HeatTreatFurnace::Storage::Space space = files.GetSpace();
        logger.Log(LogLevel::Info, "Main", "Storage has {} of {} KB free", space.free / 1024U, space.total / 1024U);
    }
}
