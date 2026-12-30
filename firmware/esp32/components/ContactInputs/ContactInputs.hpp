#ifndef ESP32_CONTACT_INPUTS_HPP
#define ESP32_CONTACT_INPUTS_HPP

#include "Sensors/Debouncer.hpp"

#include <esp_err.h>
#include <etl/singleton_base.h>
#include <hal/gpio_types.h>

#include <array>
#include <atomic>

namespace Esp32
{
    /// The contacts around the furnace, read every millisecond, without their bounce. High is closed. There can only be one
    class ContactInputs : public etl::singleton_base<ContactInputs> // How its timer finds it
    {
    public:
        enum class Contact : std::uint8_t
        {
            K1,
            K2,
            WatchdogLatch, ///< Closed once it has tripped
            Lid,
        };
        static constexpr std::size_t COUNT = 4U;

        /// @param somePins In the order of Contact
        explicit ContactInputs(const std::array<gpio_num_t, COUNT>& somePins);

        [[nodiscard]] esp_err_t Start();
        /// Open until it has been closed for 20 ms. Safe from any task
        [[nodiscard]] bool IsClosed(Contact aContact) const;

    private:
        struct Input
        {
            gpio_num_t pin = GPIO_NUM_NC;
            HeatTreatFurnace::Sensors::Debouncer contact{false};
            std::atomic<bool> isClosed{false};
        };

        static void PrivOnTimer(void*);
        void PrivSample();

        std::array<Input, COUNT> myInputs;
    };
}

#endif // ESP32_CONTACT_INPUTS_HPP
