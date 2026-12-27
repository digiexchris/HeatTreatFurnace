#include "Control/HeatRegulator.hpp"

#include <cmath>

namespace HeatTreatFurnace::Control
{
    namespace
    {
        constexpr float FULL_POWER = 100.0F;
    }

    HeatRegulator::HeatRegulator(const ControlConfig& aConfig, const Pid::PidConfig& aPidConfig)
        : myConfig(aConfig),
          myPid(aPidConfig)
    {
    }

    float HeatRegulator::Update(float aTarget, float aKilnTemp, Millis anElapsed)
    {
        const float error = aTarget - aKilnTemp;
        const float maxPower = (aKilnTemp < myConfig.lowTempThreshold) ? myConfig.lowTempMaxPower : FULL_POWER;
        const float width = myIsInBand ? (myConfig.bandWidth + myConfig.bandMargin) : myConfig.bandWidth;
        float power = 0.0F;

        myIsInBand = std::fabs(error) <= width;

        if (myIsInBand)
        {
            myPid.SetOutputLimits(0.0F, maxPower);
            power = myPid.Compute(aTarget, aKilnTemp, anElapsed);
        }
        else
        {
            myPid.Reset();
            if (error > 0.0F)
            {
                power = maxPower;
            }
        }

        return power;
    }

    void HeatRegulator::Reset()
    {
        myPid.Reset();
        myIsInBand = false;
    }

    bool HeatRegulator::IsInBand() const
    {
        return myIsInBand;
    }
}
