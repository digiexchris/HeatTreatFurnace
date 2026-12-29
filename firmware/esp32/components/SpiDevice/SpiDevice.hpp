#ifndef ESP32_SPI_DEVICE_HPP
#define ESP32_SPI_DEVICE_HPP

#include "Sensors/ISpiDevice.hpp"

#include <driver/spi_master.h>
#include <esp_err.h>
#include <hal/gpio_types.h>

namespace Esp32
{
    /// Start an SPI bus that several SpiDevices can share
    [[nodiscard]] esp_err_t StartSpiBus(spi_host_device_t aHost, gpio_num_t aClock, gpio_num_t anInput, gpio_num_t anOutput);

    /// One chip on an SPI bus, through ESP-IDF's driver. Only use it from one task
    class SpiDevice : public HeatTreatFurnace::Sensors::ISpiDevice
    {
    public:
        SpiDevice(spi_host_device_t aHost, gpio_num_t aSelect);
        ~SpiDevice() override;
        SpiDevice(const SpiDevice&) = delete;
        SpiDevice& operator=(const SpiDevice&) = delete;
        SpiDevice(SpiDevice&&) = delete;
        SpiDevice& operator=(SpiDevice&&) = delete;

        [[nodiscard]] bool SetMode(std::uint8_t aMode) override;
        [[nodiscard]] bool Transfer(etl::span<const std::uint8_t> someOutput, etl::span<std::uint8_t> anInput) override;

    private:
        void PrivRemove();

        spi_device_handle_t myHandle = nullptr;
        spi_host_device_t myHost;
        gpio_num_t mySelect;
    };
}

#endif // ESP32_SPI_DEVICE_HPP
