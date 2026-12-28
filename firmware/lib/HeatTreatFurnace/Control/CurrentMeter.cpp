#include "Control/CurrentMeter.hpp"

#include <algorithm>
#include <cmath>

namespace HeatTreatFurnace::Control
{
    CurrentMeter::CurrentMeter(const ControlConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    void CurrentMeter::SetConfig(const ControlConfig& aConfig)
    {
        myConfig = aConfig;
    }

    float CurrentMeter::ToAmps(float aReading) const
    {
        return TakeZero(aReading) * myCalibration.factor;
    }

    float CurrentMeter::TakeZero(float aReading) const
    {
        return aReading - myCalibration.zero;
    }

    float CurrentMeter::GetFactor() const
    {
        return myCalibration.isCalibrated ? myCalibration.factor : 0.0F;
    }

    bool CurrentMeter::TrySetZero(float aReading)
    {
        const bool isValid = std::fabs(aReading) <= myConfig.maxZeroOffset;

        if (isValid)
        {
            myCalibration.zero = aReading;
        }

        return isValid;
    }

    void CurrentMeter::Track(float aReading)
    {
        // An average over the last few measurements, so it follows the elements as they warm up
        constexpr std::uint32_t MIN_COUNT = 1U;
        myAverageCount = std::min(NextCount(myAverageCount), std::max(myConfig.minCalibrationReadings, MIN_COUNT));
        const auto count = static_cast<float>(myAverageCount);
        if (count >= 1.0F)
        {
            myAverage += (TakeZero(aReading) - myAverage) / count;
        }
    }

    void CurrentMeter::ResetAverage()
    {
        myAverage = 0.0F;
        myAverageCount = 0U;
    }

    Result CurrentMeter::Calibrate(float aTrueCurrent)
    {
        Result result = Result::Accepted;

        if ((myAverageCount < myConfig.minCalibrationReadings) || (!std::isfinite(myAverage)) || (myAverage <= 0.0F))
        {
            result = Result::CalibrationNotReady;
        }
        else
        {
            const float factor = aTrueCurrent / myAverage;
            if (std::isfinite(factor) && (factor >= myConfig.minCalibrationFactor) && (factor <= myConfig.maxCalibrationFactor))
            {
                myCalibration.factor = factor;
                myCalibration.normalCurrent = aTrueCurrent;
                myCalibration.isCalibrated = true;
            }
            else
            {
                result = Result::CalibrationImplausible;
            }
        }

        return result;
    }

    void CurrentMeter::ForgetNormalCurrent()
    {
        myCalibration.normalCurrent = 0.0F;
    }

    void CurrentMeter::SetCalibration(const Calibration& aCalibration)
    {
        if (IsValid(aCalibration, myConfig) && aCalibration.isCalibrated)
        {
            myCalibration = aCalibration;
        }
    }

    bool CurrentMeter::IsValid(const Calibration& aCalibration, const ControlConfig& aConfig)
    {
        return (std::fabs(aCalibration.zero) <= aConfig.maxZeroOffset) &&
               (aCalibration.factor >= aConfig.minCalibrationFactor) &&
               (aCalibration.factor <= aConfig.maxCalibrationFactor) &&
               (aCalibration.normalCurrent >= 0.0F);
    }

    Calibration CurrentMeter::GetCalibration() const
    {
        return myCalibration;
    }

    CurrentLimits CurrentMeter::GetLimits(std::optional<float> aReference) const
    {
        const float normal = aReference.value_or(myCalibration.normalCurrent);
        CurrentLimits limits;
        limits.maxOff = myConfig.maxOffCurrent;
        limits.minOn = myConfig.minOnCurrent;
        limits.maxOn = myConfig.maxOnCurrent;

        if (myCalibration.isCalibrated && (normal > 0.0F))
        {
            limits.minOn = normal * (1.0F - myConfig.currentTolerance);
            limits.maxOn = normal * (1.0F + myConfig.currentTolerance);
        }

        return limits;
    }
}
