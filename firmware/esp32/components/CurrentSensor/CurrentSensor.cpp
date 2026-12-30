#include "CurrentSensor.hpp"

#include "Text/Counting.hpp"

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_timer.h>

#include <array>
#include <cmath>

namespace Esp32
{
    namespace
    {
        using HeatTreatFurnace::Control::Micros;
        using HeatTreatFurnace::Sensors::CurrentReport;
        using HeatTreatFurnace::Sensors::CurrentSampler;

        constexpr std::uint32_t BLOCK = 100U; ///< Samples for each interrupt, which is 5 ms
        constexpr std::uint32_t BLOCK_BYTES = BLOCK * SOC_ADC_DIGI_RESULT_BYTES;
    }

    CurrentSensor::CurrentSensor(std::uint8_t aPin, std::int32_t aMicrovoltsPerAmp, std::int32_t aMiddle)
        : etl::singleton_base<CurrentSensor>(*this),
          myChannel(HeatTreatFurnace::Text::Subtract(aPin, static_cast<std::uint8_t>(1U))), // On the ESP32-S3
          myMicrovoltsPerAmp(static_cast<float>(aMicrovoltsPerAmp)),
          myMiddle(static_cast<float>(aMiddle))
    {
    }

    esp_err_t CurrentSensor::Start()
    {
        constexpr std::int64_t SECOND = 1000000;
        constexpr std::uint32_t CHANNELS = 10U;
        adc_continuous_handle_t handle = nullptr;

        esp_err_t error = (static_cast<std::uint32_t>(myChannel) < CHANNELS) ? PrivCalibrate() : ESP_ERR_INVALID_ARG;
        if (error == ESP_OK)
        {
            // The driver also keeps a copy of the samples for a task, which isn't used, so it's as small as allowed
            adc_continuous_handle_cfg_t config{};
            config.max_store_buf_size = BLOCK_BYTES;
            config.conv_frame_size = BLOCK_BYTES;
            error = adc_continuous_new_handle(&config, &handle);
        }
        if (error == ESP_OK)
        {
            adc_digi_pattern_config_t pattern{};
            pattern.atten = 3U; // ADC_ATTEN_DB_12: up to about 3.1 V
            pattern.channel = myChannel;
            pattern.unit = 0U; // ADC_UNIT_1, because Wi-Fi uses the other one
            pattern.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;
            adc_continuous_config_t config{};
            config.pattern_num = 1U;
            config.adc_pattern = &pattern;
            config.sample_freq_hz = static_cast<std::uint32_t>(SECOND / CurrentSampler::SAMPLE_TIME);
            config.conv_mode = ADC_CONV_SINGLE_UNIT_1;
            config.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
            error = adc_continuous_config(handle, &config);
        }
        if (error == ESP_OK)
        {
            adc_continuous_evt_cbs_t callbacks{};
            callbacks.on_conv_done = &CurrentSensor::PrivOnSamples;
            error = adc_continuous_register_event_callbacks(handle, &callbacks, nullptr);
        }
        if (error == ESP_OK)
        {
            error = adc_continuous_start(handle);
        }

        return error;
    }

    void CurrentSensor::Request(bool anIsOn)
    {
        const Micros now{esp_timer_get_time()};
        portENTER_CRITICAL_SAFE(&myLock);
        mySampler.Request(now, anIsOn);
        portEXIT_CRITICAL_SAFE(&myLock);
    }

    void CurrentSensor::Read(HeatTreatFurnace::Control::Readings& aReadings)
    {
        constexpr Micros MAX_AGE{100000};
        constexpr float MAX_MIDDLE_ERROR = 200.0F; // Resistors that are 5% out give half of this
        constexpr float MICROVOLTS = 1000.0F; // In a millivolt

        portENTER_CRITICAL(&myLock);
        const CurrentReport report = mySampler.Take();
        portEXIT_CRITICAL(&myLock);

        const float scale = (myStep * MICROVOLTS) / myMicrovoltsPerAmp;
        aReadings.current = GetRms(report.latest) * scale;
        aReadings.peakCurrent = GetRms(report.peak) * scale;
        aReadings.ssr.onCurrent = GetRms(report.on) * scale;
        aReadings.ssr.offCurrent = GetRms(report.off) * scale;
        aReadings.ssr.onChecks = report.onChecks;
        aReadings.ssr.offChecks = report.offChecks;
        aReadings.mainsCycle = report.mainsCycle;

        const Micros age = Micros{esp_timer_get_time()} - report.lastSample;
        const float middle = myOffset + (static_cast<float>(report.middle) * myStep);
        aReadings.isCurrentValid = (age.count() <= MAX_AGE.count()) && (std::fabs(middle - myMiddle) <= MAX_MIDDLE_ERROR);
    }

    bool CurrentSensor::PrivOnSamples(adc_continuous_handle_t, const adc_continuous_evt_data_t* anEvent, void*)
    {
        const Micros now{esp_timer_get_time()};
        const etl::span<const std::uint8_t> bytes(anEvent->conv_frame_buffer, static_cast<std::size_t>(anEvent->size));

        // Without the first, instance would throw, and that code is in flash
        if (is_valid() && (bytes.size() == BLOCK_BYTES))
        {
            std::array<std::uint16_t, BLOCK> samples{};
            std::size_t at = 0U;
            // Each result is 4 bytes, and the value is the lowest 12 bits
            for (std::uint16_t& sample : samples)
            {
                constexpr std::uint32_t HIGH_BITS = 0x0FU;
                const auto low = static_cast<std::uint32_t>(bytes[at]);
                const auto high = static_cast<std::uint32_t>(bytes[HeatTreatFurnace::Text::Next(at)]);
                sample = static_cast<std::uint16_t>(low | ((high & HIGH_BITS) << 8U));
                at = HeatTreatFurnace::Text::Add(at, static_cast<std::size_t>(SOC_ADC_DIGI_RESULT_BYTES));
            }

            CurrentSensor& sensor = instance();
            portENTER_CRITICAL_ISR(&sensor.myLock);
            sensor.mySampler.AddSamples(samples, now);
            portEXIT_CRITICAL_ISR(&sensor.myLock);
        }
        return false;
    }

    esp_err_t CurrentSensor::PrivCalibrate()
    {
        // Two points either side of the middle. The line between them is all that an RMS needs
        constexpr auto LOW = 1000; // An int, as ESP-IDF needs, and the same for the others here
        constexpr auto HIGH = 3000;
        auto atLow = 0;
        auto atHigh = 0;
        adc_cali_handle_t handle = nullptr;
        const adc_cali_curve_fitting_config_t config{ADC_UNIT_1, ADC_CHANNEL_0 /* the S3's are all the same */, ADC_ATTEN_DB_12, ADC_BITWIDTH_12};

        esp_err_t error = adc_cali_create_scheme_curve_fitting(&config, &handle);
        if (error == ESP_OK)
        {
            error = adc_cali_raw_to_voltage(handle, LOW, &atLow);
        }
        if (error == ESP_OK)
        {
            error = adc_cali_raw_to_voltage(handle, HIGH, &atHigh);
        }
        if (error == ESP_OK)
        {
            constexpr auto STEPS = static_cast<float>(HIGH - LOW);
            myStep = (static_cast<float>(atHigh) - static_cast<float>(atLow)) / STEPS;
            myOffset = static_cast<float>(atLow) - (myStep * static_cast<float>(LOW));
        }
        if (handle != nullptr)
        {
            static_cast<void>(adc_cali_delete_scheme_curve_fitting(handle));
        }

        return error;
    }
}
