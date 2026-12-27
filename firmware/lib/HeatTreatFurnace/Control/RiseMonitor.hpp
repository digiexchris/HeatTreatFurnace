#ifndef HEATTREATFURNACE_CONTROL_RISE_MONITOR_HPP
#define HEATTREATFURNACE_CONTROL_RISE_MONITOR_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"

#include <optional>

namespace HeatTreatFurnace::Control
{
    /**
     * @brief Notices that the kiln is being heated but its temperature isn't rising
     *
     * Catches a thermocouple that has come out of the kiln, which still reads normally. Time counts in proportion to
     * power, so a kiln limited to half power gets twice as long.
     */
    class RiseMonitor
    {
    public:
        explicit RiseMonitor(const ControlConfig& aConfig);

        /// Returns true if the kiln should have risen by now. Without a target, or close to it, there is nothing to check
        bool Update(const std::optional<float>& aTarget, float aKilnTemp, float aPower, Millis anElapsed);

    private:
        ControlConfig myConfig;
        std::optional<float> myLowest;
        float myHeatingMs = 0.0F; ///< As if at full power
    };
}

#endif // HEATTREATFURNACE_CONTROL_RISE_MONITOR_HPP
