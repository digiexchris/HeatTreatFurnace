#include "ContactInputs.hpp"

#include "Text/Counting.hpp"

#include <driver/gpio.h>
#include <esp_timer.h>

namespace Esp32
{
    ContactInputs::ContactInputs(const std::array<gpio_num_t, COUNT>& somePins)
        : etl::singleton_base<ContactInputs>(*this)
    {
        std::size_t index = 0U;
        for (Input& input : myInputs)
        {
            input.pin = somePins.at(index);
            index = HeatTreatFurnace::Text::Next(index);
        }
    }

    esp_err_t ContactInputs::Start()
    {
        esp_err_t error = ESP_OK;
        for (const Input& input : myInputs)
        {
            if (error == ESP_OK)
            {
                error = gpio_set_direction(input.pin, GPIO_MODE_INPUT);
            }
            if (error == ESP_OK)
            {
                // As well as the ones on the board, so that a loose wire reads as open
                error = gpio_set_pull_mode(input.pin, GPIO_PULLDOWN_ONLY);
            }
        }

        esp_timer_handle_t timer = nullptr;
        if (error == ESP_OK)
        {
            constexpr bool SKIP_MISSED = true; // A flash write holds it up. Catching up would read the same moment many times
            const esp_timer_create_args_t config{&ContactInputs::PrivOnTimer, nullptr, ESP_TIMER_TASK, "contacts", SKIP_MISSED};
            error = esp_timer_create(&config, &timer);
        }
        if (error == ESP_OK)
        {
            constexpr std::uint64_t MILLISECOND = 1000U;
            error = esp_timer_start_periodic(timer, MILLISECOND);
        }

        return error;
    }

    bool ContactInputs::IsClosed(Contact aContact) const
    {
        return myInputs.at(static_cast<std::size_t>(aContact)).isClosed.load();
    }

    void ContactInputs::PrivOnTimer(void*)
    {
        instance().PrivSample();
    }

    void ContactInputs::PrivSample()
    {
        constexpr HeatTreatFurnace::Control::Millis INTERVAL{1};
        for (Input& input : myInputs)
        {
            if (input.contact.Update(gpio_get_level(input.pin) != 0, INTERVAL))
            {
                input.isClosed.store(input.contact.IsClosed());
            }
        }
    }
}
