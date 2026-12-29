#include "SpiDevice.hpp"

namespace Esp32
{
    namespace
    {
        constexpr std::int32_t CLOCK_HZ = 1000000; ///< Both chips allow 5 MHz. Slower copes better with long wires
        constexpr std::size_t MAX_TRANSFER = 32U;
    }

    esp_err_t StartSpiBus(spi_host_device_t aHost, gpio_num_t aClock, gpio_num_t anInput, gpio_num_t anOutput)
    {
        // In the order of its members, because naming the ones in a union breaks a MISRA rule
        constexpr std::int32_t UNUSED = -1;
        const spi_bus_config_t config{{anOutput}, {anInput}, aClock, {UNUSED}, {UNUSED}, UNUSED, UNUSED, UNUSED, UNUSED, false,
                                      static_cast<int>(MAX_TRANSFER), SPICOMMON_BUSFLAG_MASTER, ESP_INTR_CPU_AFFINITY_AUTO, 0};
        // Without DMA, the driver copies through the SPI's own memory, and never allocates any
        return spi_bus_initialize(aHost, &config, SPI_DMA_DISABLED);
    }

    SpiDevice::SpiDevice(spi_host_device_t aHost, gpio_num_t aSelect)
        : HeatTreatFurnace::Sensors::ISpiDevice(),
          myHost(aHost),
          mySelect(aSelect)
    {
    }

    SpiDevice::~SpiDevice()
    {
        PrivRemove();
    }

    bool SpiDevice::SetMode(std::uint8_t aMode)
    {
        PrivRemove();
        spi_device_interface_config_t config{};
        config.mode = aMode;
        config.clock_speed_hz = CLOCK_HZ;
        config.spics_io_num = mySelect;
        config.queue_size = 1;
        return spi_bus_add_device(myHost, &config, &myHandle) == ESP_OK;
    }

    bool SpiDevice::Transfer(etl::span<const std::uint8_t> someOutput, etl::span<std::uint8_t> anInput)
    {
        const bool isAllowed = (myHandle != nullptr) && (someOutput.size() == anInput.size()) && (anInput.size() <= MAX_TRANSFER);
        esp_err_t error = ESP_ERR_INVALID_STATE;

        if (isAllowed)
        {
            const std::size_t bits = someOutput.size() << 3U;
            spi_transaction_t transaction{0U, 0U, 0U, bits, 0U, 0U, nullptr, {someOutput.data()}, {anInput.data()}};
            error = spi_device_polling_transmit(myHandle, &transaction); // Under 0.2 ms, so waiting is quicker than switching tasks
        }

        return error == ESP_OK;
    }

    void SpiDevice::PrivRemove()
    {
        if (myHandle != nullptr)
        {
            static_cast<void>(spi_bus_remove_device(myHandle));
            myHandle = nullptr;
        }
    }
}
