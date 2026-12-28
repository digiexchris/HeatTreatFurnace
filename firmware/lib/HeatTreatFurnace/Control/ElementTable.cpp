#include "Control/ElementTable.hpp"

#include <etl/algorithm.h>
#include <etl/vector.h>

#include <cmath>

namespace HeatTreatFurnace::Control
{
    namespace
    {
        constexpr std::uint32_t MIN_READINGS = 5U;
        constexpr std::uint32_t MAX_READINGS = 1000U;
        /// How far one run moves the table, so that one odd run doesn't move it much
        constexpr float RUN_SHARE = 0.25F;

        using Drifts = etl::vector<float, ELEMENT_BAND_COUNT>;

        [[nodiscard]] std::uint32_t FindBand(float aKilnTemp)
        {
            constexpr float BAND_WIDTH = 50.0F;
            constexpr auto LAST = static_cast<float>(ELEMENT_BAND_COUNT) - 1.0F;
            const float band = std::floor(aKilnTemp / BAND_WIDTH);
            // Also the first band for a NaN temperature
            const float limited = (band > 0.0F) ? etl::min(band, LAST) : 0.0F;
            return static_cast<std::uint32_t>(limited);
        }

        /// The one in the middle, which a few odd ones don't move
        [[nodiscard]] float GetMedian(Drifts& someDrifts)
        {
            etl::sort(someDrifts.begin(), someDrifts.end());
            const std::size_t size = someDrifts.size();
            const std::size_t middle = size / 2U;
            float median = someDrifts.at(middle);
            if (((size % 2U) == 0U) && (middle > 0U))
            {
                median = (median + someDrifts.at(middle - 1U)) / 2.0F;
            }
            return median;
        }
    }

    void ElementTable::Restore(const ElementBands& someBands)
    {
        myReport.bands = someBands;
        PrivUpdateAgeing();
    }

    void ElementTable::Track(float aKilnTemp, float aReading, float aFactor)
    {
        if (std::isfinite(aKilnTemp) && std::isfinite(aReading))
        {
            const std::uint32_t band = FindBand(aKilnTemp);
            Measured& measured = myRun.at(band);
            measured.count = etl::min(NextCount(measured.count), MAX_READINGS);
            measured.mean += (aReading - measured.mean) / static_cast<float>(measured.count);
            myHasRun = true;

            const bool isLearned = myReport.bands.at(band).current > 0.0F;
            if ((aFactor > 0.0F) && (!isLearned) && (measured.count >= MIN_READINGS))
            {
                PrivLearn(band, aFactor);
            }
        }
    }

    void ElementTable::Restart(float aFactor)
    {
        myReport.bands = ElementBands{};
        myReport.restartNumber = NextCount(myReport.restartNumber);
        myReport.changeNumber = NextCount(myReport.changeNumber);

        for (std::uint32_t band = 0U; band < ELEMENT_BAND_COUNT; ++band)
        {
            if (myRun.at(band).count >= MIN_READINGS)
            {
                PrivLearn(band, aFactor);
            }
        }
        PrivUpdateAgeing();
    }

    void ElementTable::Replace(const ElementBands& someBands)
    {
        EndRun(0.0F);
        Restart(0.0F);
        Restore(someBands);
    }

    void ElementTable::EndRun(float aFactor)
    {
        if (aFactor > 0.0F)
        {
            PrivFinishRun(aFactor);
        }
        for (Measured& measured : myRun)
        {
            measured.mean = 0.0F;
            measured.count = 0U;
            measured.isNew = false;
        }
        myHasRun = false;
    }

    bool ElementTable::HasRun() const
    {
        return myHasRun;
    }

    std::optional<float> ElementTable::GetCurrent(float aKilnTemp) const
    {
        const std::uint32_t band = FindBand(aKilnTemp);
        const float current = myReport.bands.at(band).current;
        std::optional<float> result;
        if (current > 0.0F)
        {
            result = current;
        }
        return result;
    }

    std::optional<float> ElementTable::GetReference(float aKilnTemp) const
    {
        std::optional<float> result;
        const std::uint32_t nearest = PrivFindNearest(FindBand(aKilnTemp));
        if (nearest < ELEMENT_BAND_COUNT)
        {
            result = myReport.bands.at(nearest).reference;
        }
        return result;
    }

    const ElementReport& ElementTable::GetReport() const&
    {
        return myReport;
    }

    std::uint32_t ElementTable::PrivFindNearest(std::uint32_t aBand) const
    {
        std::uint32_t nearest = ELEMENT_BAND_COUNT;
        std::uint32_t shortest = ELEMENT_BAND_COUNT;
        for (std::uint32_t band = 0U; band < ELEMENT_BAND_COUNT; ++band)
        {
            const std::uint32_t distance = (band > aBand) ? (band - aBand) : (aBand - band);
            if ((myReport.bands.at(band).reference > 0.0F) && (distance < shortest))
            {
                nearest = band;
                shortest = distance;
            }
        }
        return nearest;
    }

    float ElementTable::PrivFindReference(std::uint32_t aBand, float aCurrent, float aFactor) const
    {
        float reference = aCurrent;
        const std::uint32_t nearest = PrivFindNearest(aBand);
        if (nearest < ELEMENT_BAND_COUNT)
        {
            // The elements may have aged since the others were learned, so take that off
            const ElementBand& other = myReport.bands.at(nearest);
            const Measured& measured = myRun.at(nearest);
            const float now = (measured.count >= MIN_READINGS) ? (measured.mean * aFactor) : other.current;
            const float drift = other.reference / now;
            if (std::isfinite(drift))
            {
                reference = aCurrent * drift;
            }
        }
        return reference;
    }

    void ElementTable::PrivLearn(std::uint32_t aBand, float aFactor)
    {
        const float current = myRun.at(aBand).mean * aFactor;
        if (current > 0.0F)
        {
            const float reference = PrivFindReference(aBand, current, aFactor);
            myReport.bands.at(aBand) = ElementBand{current, reference};
            myRun.at(aBand).isNew = true;
            myReport.changeNumber = NextCount(myReport.changeNumber);
        }
    }

    void ElementTable::PrivFinishRun(float aFactor)
    {
        Drifts drifts;
        for (std::uint32_t index = 0U; index < ELEMENT_BAND_COUNT; ++index)
        {
            const Measured& measured = myRun.at(index);
            ElementBand& band = myReport.bands.at(index);
            const float current = measured.mean * aFactor;
            if ((measured.count >= MIN_READINGS) && (band.current > 0.0F) && (band.reference > 0.0F) && (current > 0.0F))
            {
                if (measured.isNew)
                {
                    // Learned from its first few readings, so replace it with the whole run's
                    band.reference *= current / band.current;
                    band.current = current;
                }
                else
                {
                    band.current += (current - band.current) * RUN_SHARE;
                }
                drifts.push_back((current / band.reference) - 1.0F);
            }
        }

        constexpr std::size_t MIN_BANDS = 3U;
        if (drifts.size() >= MIN_BANDS)
        {
            myReport.runDrift = GetMedian(drifts);
            myReport.runNumber = NextCount(myReport.runNumber);
        }
        if (!drifts.empty())
        {
            myReport.changeNumber = NextCount(myReport.changeNumber);
        }
        PrivUpdateAgeing();
    }

    void ElementTable::PrivUpdateAgeing()
    {
        Drifts drifts;
        for (const ElementBand& band : myReport.bands)
        {
            if ((band.current > 0.0F) && (band.reference > 0.0F))
            {
                drifts.push_back((band.current / band.reference) - 1.0F);
            }
        }
        myReport.ageing = drifts.empty() ? 0.0F : GetMedian(drifts);
    }
}
