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
        return (aReading - myCalibration.zero) * myCalibration.factor;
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

    void CurrentMeter::Track(float aReading, bool anIsSsrOn, Millis anElapsed)
    {
        myOnTime = anIsSsrOn ? (myOnTime + anElapsed) : Millis{0};

        if (myOnTime.count() > myConfig.ssrSettleTime.count())
        {
            // An average over the last few seconds of on time, so it follows the elements as they warm up
            const float reading = aReading - myCalibration.zero;
            const Millis time = std::min(myAverageTime + anElapsed, myConfig.minCalibrationTime);
            const auto timeMs = static_cast<float>(time.count());
            if (timeMs >= 1.0F)
            {
                const float weight = static_cast<float>(anElapsed.count()) / timeMs;
                myAverage += (reading - myAverage) * std::min(weight, 1.0F);
                myAverageTime = time;
            }
        }
    }

    void CurrentMeter::ResetAverage()
    {
        myAverage = 0.0F;
        myAverageTime = Millis{0};
        myOnTime = Millis{0};
    }

    Result CurrentMeter::Calibrate(float aTrueCurrent)
    {
        Result result = Result::Accepted;

        if ((myAverageTime.count() < myConfig.minCalibrationTime.count()) || (!std::isfinite(myAverage)) || (myAverage <= 0.0F))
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

    void CurrentMeter::SetCalibration(const Calibration& aCalibration)
    {
        const bool isValid = (std::fabs(aCalibration.zero) <= myConfig.maxZeroOffset) &&
                             (aCalibration.factor >= myConfig.minCalibrationFactor) &&
                             (aCalibration.factor <= myConfig.maxCalibrationFactor) &&
                             (aCalibration.normalCurrent > 0.0F);

        if (isValid && aCalibration.isCalibrated)
        {
            myCalibration = aCalibration;
        }
    }

    Calibration CurrentMeter::GetCalibration() const
    {
        return myCalibration;
    }

    CurrentLimits CurrentMeter::GetLimits() const
    {
        CurrentLimits limits;
        limits.maxOff = myConfig.maxOffCurrent;
        limits.minOn = myConfig.minOnCurrent;
        limits.maxOn = myConfig.maxOnCurrent;

        if (myCalibration.isCalibrated)
        {
            limits.minOn = myCalibration.normalCurrent * (1.0F - myConfig.currentTolerance);
            limits.maxOn = myCalibration.normalCurrent * (1.0F + myConfig.currentTolerance);
        }

        return limits;
    }
}
