#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace FurnaceBench
{
    struct WaveSettings
    {
        std::int32_t peak = 0; ///< In 1/256 of an output step
        std::int32_t middle = 128; ///< Output while no current flows, in steps
        std::uint32_t ssrDelay = 0U; ///< In samples, besides waiting for the mains to cross zero
        bool canConduct = false; ///< Everything but the SSR lets current through
        bool isSsrStuckOn = false;
        bool isSsrStuckOff = false;
    };

    /// Totals since the start. They wrap around, so compare them by subtracting
    struct WaveCounts
    {
        std::uint32_t samples = 0U;
        std::uint32_t ssrOn = 0U; ///< Samples with the controller's SSR pin on
        std::uint32_t conducting = 0U; ///< Samples with current flowing
        std::uint32_t switches = 0U; ///< Of the SSR pin
        std::uint32_t lastOn = 0U; ///< Length of the latest whole pulse, and of the gap before or after it
        std::uint32_t lastOff = 0U;
        bool isSsrOn = false;
    };

    /**
     * @brief The current sensor's signal: a mains wave that the SSR switches
     *
     * Like a zero-crossing SSR, it only switches when the wave crosses zero. Runs in an interrupt on the ESP32,
     * so there's no floating point, and nothing that waits.
     */
    class MainsWave
    {
    public:
        static constexpr std::uint32_t SAMPLES_PER_CYCLE = 128U;
        static constexpr std::uint32_t MAX_DELAY = 8191U; ///< In samples: just over 1 s at 60 Hz

        /// Move on by one sample. Returns the output, from 0 to 255
        std::uint8_t Step(bool anIsSsrOn, const WaveSettings& someSettings);

        [[nodiscard]] const WaveCounts& GetCounts() const { return myCounts; }

    private:
        [[nodiscard]] bool PrivDelay(bool anIsSsrOn, std::uint32_t aDelay);

        std::array<std::uint32_t, (MAX_DELAY + 1U) / 32U> myPast{}; ///< The SSR pin, one bit for each sample
        WaveCounts myCounts;
        std::uint32_t myPlace = 0U; ///< In myPast
        std::uint32_t myPhase = 0U;
        std::uint32_t myLength = 0U; ///< Samples since the SSR pin changed
        bool myIsConducting = false;
    };
}
