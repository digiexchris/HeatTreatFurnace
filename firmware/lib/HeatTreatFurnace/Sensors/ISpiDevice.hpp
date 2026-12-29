#ifndef HEATTREATFURNACE_SENSORS_ISPI_DEVICE_HPP
#define HEATTREATFURNACE_SENSORS_ISPI_DEVICE_HPP

#include <etl/span.h>

#include <cstdint>

namespace HeatTreatFurnace::Sensors
{
    /// One chip on the SPI bus, with its own chip select pin. Implemented by the ESP32 driver and tests
    class ISpiDevice
    {
    public:
        virtual ~ISpiDevice() = default;
        ISpiDevice(const ISpiDevice&) = delete;
        ISpiDevice& operator=(const ISpiDevice&) = delete;
        ISpiDevice(ISpiDevice&&) = delete;
        ISpiDevice& operator=(ISpiDevice&&) = delete;

        /// SPI mode 0 or 1. Called before the first Transfer
        [[nodiscard]] virtual bool SetMode(std::uint8_t aMode) = 0;

        /// Send and receive the same number of bytes at once. Returns false if the bus failed
        [[nodiscard]] virtual bool Transfer(etl::span<const std::uint8_t> someOutput, etl::span<std::uint8_t> anInput) = 0;

    protected:
        ISpiDevice() = default;
    };
}

#endif // HEATTREATFURNACE_SENSORS_ISPI_DEVICE_HPP
