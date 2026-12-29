#include "FurnaceBench/MainsWave.hpp"

#include <algorithm>
#include <cmath>

namespace FurnaceBench
{
    namespace
    {
        constexpr std::int32_t FULL = 16384;
        constexpr int SCALE_BITS = 22; // FULL, and the 1/256 steps of the peak
        constexpr std::int64_t SCALE = 1LL << SCALE_BITS;
        constexpr double PI = 3.14159265358979323846;
        using Sine = std::array<std::int16_t, MainsWave::SAMPLES_PER_CYCLE>;

        [[nodiscard]] Sine MakeSine()
        {
            Sine sine{};
            for (std::size_t i = 0U; i < sine.size(); ++i)
            {
                const double angle = 2.0 * PI * static_cast<double>(i) / static_cast<double>(sine.size());
                sine[i] = static_cast<std::int16_t>(std::lround(std::sin(angle) * FULL));
            }
            return sine;
        }

        const Sine SINE = MakeSine();
    }

    std::uint8_t MainsWave::Step(bool anIsSsrOn, const WaveSettings& someSettings)
    {
        const bool isSsrOn = (PrivDelay(anIsSsrOn, someSettings.ssrDelay) || someSettings.isSsrStuckOn) && !someSettings.isSsrStuckOff;

        ++myCounts.samples;
        myCounts.ssrOn += anIsSsrOn ? 1U : 0U;
        if (anIsSsrOn != myCounts.isSsrOn)
        {
            (myCounts.isSsrOn ? myCounts.lastOn : myCounts.lastOff) = myLength;
            myCounts.isSsrOn = anIsSsrOn;
            ++myCounts.switches;
            myLength = 0U;
        }
        ++myLength;

        // A contactor cuts the current at once, even between crossings
        const bool isCrossing = (myPhase % (SAMPLES_PER_CYCLE / 2U)) == 0U;
        myIsConducting = (isCrossing ? isSsrOn : myIsConducting) && someSettings.canConduct;
        myCounts.conducting += myIsConducting ? 1U : 0U;

        const std::int64_t height = myIsConducting ? (static_cast<std::int64_t>(SINE[myPhase]) * someSettings.peak + SCALE / 2) >> SCALE_BITS : 0;
        myPhase = (myPhase + 1U) % SAMPLES_PER_CYCLE;
        return static_cast<std::uint8_t>(std::clamp<std::int64_t>(someSettings.middle + height, 0, 255));
    }

    bool MainsWave::PrivDelay(bool anIsSsrOn, std::uint32_t aDelay)
    {
        const std::uint32_t bit = 1U << (myPlace % 32U);
        std::uint32_t& word = myPast[myPlace / 32U];
        word = anIsSsrOn ? (word | bit) : (word & ~bit);

        const std::uint32_t past = (myPlace - std::min(aDelay, MAX_DELAY)) & MAX_DELAY;
        const bool wasOn = ((myPast[past / 32U] >> (past % 32U)) & 1U) != 0U;
        myPlace = (myPlace + 1U) & MAX_DELAY;
        return wasOn;
    }
}
