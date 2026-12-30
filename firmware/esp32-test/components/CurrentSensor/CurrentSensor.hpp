#ifndef ESP32_TEST_CURRENT_SENSOR_HPP
#define ESP32_TEST_CURRENT_SENSOR_HPP

#include <atomic>

namespace Esp32
{
    /**
     * @brief Takes the place of the real one, which can't be linked here
     *
     * ESP-IDF calibrates the ADC at startup if anything uses it, and the emulator has none, so it would wait for ever.
     */
    class CurrentSensor
    {
    public:
        void Request(bool anIsOn)
        {
            ++(anIsOn ? onRequests : offRequests);
        }

        std::atomic<int> onRequests{0};
        std::atomic<int> offRequests{0};
    };
}

#endif // ESP32_TEST_CURRENT_SENSOR_HPP
