#include "Sensors/CurrentSampler.hpp"

#include "Text/Counting.hpp"

#include <algorithm>
#include <cmath>

namespace HeatTreatFurnace::Sensors
{
    namespace
    {
        constexpr std::uint32_t MIDDLE_SCALE = 16384U; ///< Also how many samples it averages over
        constexpr std::uint32_t PERIOD_SCALE = 256U;
        constexpr std::uint32_t CONVERTER_MIDDLE = 2048U;

        [[nodiscard]] std::uint32_t GetDistance(std::uint32_t aNumber, std::uint32_t anOther)
        {
            return (aNumber > anOther) ? Text::Subtract(aNumber, anOther) : Text::Subtract(anOther, aNumber);
        }

        /// At most 2048 squared, so 1000 of them fit in 32 bits
        [[nodiscard]] std::uint32_t GetSquare(std::uint32_t aSample)
        {
            const std::uint32_t distance = GetDistance(aSample, CONVERTER_MIDDLE);
            return Text::Multiply(distance, distance);
        }
    }

    float GetRms(const Swing& aSwing)
    {
        return std::sqrt(static_cast<float>(aSwing.meanSquare) / static_cast<float>(Swing::SCALE));
    }

    void CurrentSampler::Request(Control::Micros aTime, bool anIsOn)
    {
        myRequestTime = aTime;
        myIsRequestOn = anIsOn;
        myIsRequested = true;
    }

    void CurrentSampler::AddSamples(const etl::span<const std::uint16_t>& someSamples, Control::Micros anEnd)
    {
        constexpr Control::Micros MAX_GAP{2000}; // An interrupt can be late by less than this
        constexpr Control::Micros INTERVAL{SAMPLE_TIME};
        Control::Micros time = anEnd - (INTERVAL * static_cast<std::int64_t>(someSamples.size()));
        const Control::Micros gap = time - myReport.lastSample;

        if ((!myHasSamples) || (gap.count() > MAX_GAP.count()))
        {
            myStored = 0U;
            myCount = 0U;
            mySum = 0U;
            mySquares = 0U;
            myIsArmed = false;
            myCrossing = 0U;
            mySinceRise = CAPACITY;
        }
        PrivChooseLength();

        std::uint64_t highest = 0U;
        for (const std::uint16_t value : someSamples)
        {
            const auto sample = static_cast<std::uint32_t>(value);
            time += INTERVAL;
            PrivAdd(sample);
            PrivFindCycle(sample);

            const bool isFull = myCount == myLength;
            if (isFull)
            {
                highest = std::max(highest, PrivGetSpread());
            }
            if (myIsRequested && (time.count() >= myRequestTime.count()))
            {
                myIsRequested = false;
                if (isFull && myIsRequestOn)
                {
                    myReport.on = PrivGetSwing(PrivGetSpread());
                    myReport.onChecks = Control::NextCount(myReport.onChecks);
                }
                else if (isFull)
                {
                    myReport.off = PrivGetSwing(PrivGetSpread());
                    myReport.offChecks = Control::NextCount(myReport.offChecks);
                }
                else
                {
                    // Samples are missing
                }
            }
        }

        if (myCount == myLength)
        {
            const Swing swing = PrivGetSwing(highest);
            myReport.latest = PrivGetSwing(PrivGetSpread());
            myReport.peak.meanSquare = std::max(myReport.peak.meanSquare, swing.meanSquare);
        }
        myReport.lastSample = anEnd;
        myReport.middle = myMiddle / MIDDLE_SCALE;
        myReport.mainsCycle = (myPeriods < 2U) ? Control::Micros{0} : ((INTERVAL * static_cast<std::int64_t>(myPeriod)) / PERIOD_SCALE);
    }

    CurrentReport CurrentSampler::Take()
    {
        const CurrentReport report = myReport;
        myReport.peak = myReport.latest;
        return report;
    }

    void CurrentSampler::PrivChooseLength()
    {
        constexpr std::uint32_t SMALLEST_CHANGE = 3U; // Each change means adding everything up again
        constexpr std::uint32_t HALF = PERIOD_SCALE / 2U;
        const std::uint32_t length = std::min(Text::Add(Text::Multiply(myPeriod, 2U), HALF) / PERIOD_SCALE, CAPACITY);

        if ((myPeriods >= 2U) && (GetDistance(length, myLength) >= SMALLEST_CHANGE))
        {
            myLength = length;
            myCount = std::min(myStored, myLength);
            mySum = 0U;
            mySquares = 0U;
            std::uint32_t age = myCount;
            while (age > 0U)
            {
                const std::uint32_t sample = PrivGetSample(age);
                mySum = Text::Add(mySum, sample);
                mySquares = Text::Add(mySquares, GetSquare(sample));
                age = Text::Subtract(age, 1U);
            }
        }
    }

    void CurrentSampler::PrivAdd(std::uint32_t aSample)
    {
        const std::uint32_t sample = std::min(aSample, MAX_SAMPLE);

        if (myCount == myLength)
        {
            const std::uint32_t oldest = PrivGetSample(myLength);
            mySum = Text::Subtract(mySum, oldest);
            mySquares = Text::Subtract(mySquares, GetSquare(oldest));
        }
        else
        {
            myCount = Text::Next(myCount);
        }

        mySum = Text::Add(mySum, sample);
        mySquares = Text::Add(mySquares, GetSquare(sample));
        mySamples.at(static_cast<std::size_t>(myNext % CAPACITY)) = static_cast<std::uint16_t>(sample);
        myNext = Text::Next(myNext) % CAPACITY;
        myStored = std::min(Text::Next(myStored), CAPACITY);
        myMiddle = myHasSamples ? Text::Add(Text::Subtract(myMiddle, myMiddle / MIDDLE_SCALE), sample) : Text::Multiply(sample, MIDDLE_SCALE);
        myHasSamples = true;
    }

    void CurrentSampler::PrivFindCycle(std::uint32_t aSample)
    {
        constexpr std::uint32_t NOISE = 60U; // About 50 mV
        constexpr std::uint32_t SHORTEST = 286U; // 70 Hz
        constexpr std::uint32_t LONGEST = CAPACITY / 2U;
        constexpr std::uint32_t MAX_PERIODS = 16U;
        const std::uint32_t middle = myMiddle / MIDDLE_SCALE;
        mySinceRise = std::min(Text::Next(mySinceRise), CAPACITY);

        if (Text::Add(aSample, NOISE) < middle)
        {
            myIsArmed = true;
            myCrossing = 0U;
        }
        else if (myIsArmed && (aSample >= middle))
        {
            if (myCrossing == 0U)
            {
                myCrossing = mySinceRise;
            }
            // It has to rise well above the middle too, or the current stopping would look like a crossing
            if (aSample > Text::Add(middle, NOISE))
            {
                if ((myCrossing >= SHORTEST) && (myCrossing <= LONGEST))
                {
                    const std::uint32_t before = Text::Multiply(myPeriod, std::min(myPeriods, Text::Subtract(MAX_PERIODS, 1U)));
                    myPeriods = std::min(Text::Next(myPeriods), MAX_PERIODS);
                    constexpr std::uint32_t NONE_IS_ONE = 1U; // For the division. There's always at least one here
                    myPeriod = Text::Add(before, Text::Multiply(myCrossing, PERIOD_SCALE)) / std::max(myPeriods, NONE_IS_ONE);
                }
                mySinceRise = Text::Subtract(mySinceRise, myCrossing);
                myIsArmed = false;
            }
        }
        else
        {
            // Not rising through the middle
        }
    }

    std::uint32_t CurrentSampler::PrivGetSample(std::uint32_t anAge) const
    {
        const std::uint32_t index = Text::Subtract(Text::Add(myNext, CAPACITY), anAge) % CAPACITY;
        return static_cast<std::uint32_t>(mySamples.at(static_cast<std::size_t>(index)));
    }

    std::uint64_t CurrentSampler::PrivGetSpread() const
    {
        const std::uint32_t sum = GetDistance(mySum, Text::Multiply(myCount, CONVERTER_MIDDLE));
        const std::uint64_t squares = static_cast<std::uint64_t>(mySquares) * static_cast<std::uint64_t>(myCount);
        return Text::Subtract(squares, static_cast<std::uint64_t>(sum) * static_cast<std::uint64_t>(sum));
    }

    Swing CurrentSampler::PrivGetSwing(std::uint64_t aSpread) const
    {
        constexpr std::uint32_t NONE_IS_ONE = 1U;
        const auto count = static_cast<std::uint64_t>(std::max(myCount, NONE_IS_ONE));
        // Under 2048 squared times the count, so it fits
        const auto perSample = static_cast<std::uint32_t>(aSpread / count);
        const std::uint64_t scaled = static_cast<std::uint64_t>(perSample) * static_cast<std::uint64_t>(Swing::SCALE);
        return Swing{static_cast<std::uint32_t>(scaled / count)};
    }
}
