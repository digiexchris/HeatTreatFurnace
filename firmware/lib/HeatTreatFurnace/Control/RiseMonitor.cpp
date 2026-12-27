#include "Control/RiseMonitor.hpp"

#include <algorithm>

namespace HeatTreatFurnace::Control
{
    RiseMonitor::RiseMonitor(const ControlConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    bool RiseMonitor::Update(const std::optional<float>& aTarget, float aKilnTemp, float aPower, Millis anElapsed)
    {
        constexpr float FULL_POWER = 100.0F;
        const bool shouldRise = aTarget.has_value() && ((aTarget.value_or(0.0F) - aKilnTemp) > myConfig.minRise);
        const float lowest = std::min(myLowest.value_or(aKilnTemp), aKilnTemp);

        if (shouldRise && ((aKilnTemp - lowest) < myConfig.minRise))
        {
            myLowest = lowest;
            myHeatingMs += static_cast<float>(anElapsed.count()) * (aPower / FULL_POWER);
        }
        else
        {
            myLowest.reset();
            myHeatingMs = 0.0F;
        }

        const bool isEnabled = myConfig.noRiseTime.count() > 0;
        return isEnabled && (myHeatingMs >= static_cast<float>(myConfig.noRiseTime.count()));
    }
}
