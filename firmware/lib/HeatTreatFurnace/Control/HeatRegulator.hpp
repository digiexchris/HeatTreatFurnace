#ifndef HEATTREATFURNACE_CONTROL_HEAT_REGULATOR_HPP
#define HEATTREATFURNACE_CONTROL_HEAT_REGULATOR_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"
#include "Pid/PidController.hpp"

namespace HeatTreatFurnace::Control
{
    /**
     * @brief Works out how much power reaches the target
     *
     * Full power below the temperature band, PID inside it, nothing above it. All of it is capped while the kiln is cold.
     */
    class HeatRegulator
    {
    public:
        HeatRegulator(const ControlConfig& aConfig, const Pid::PidConfig& aPidConfig);

        /// Returns the power, from 0 to 100%
        float Update(float aTarget, float aKilnTemp, Millis anElapsed);

        /// Forget the PID history. Call whenever nothing is heating
        void Reset();

        /// True if the kiln was within the band at the last update, so the profile clock may run
        [[nodiscard]] bool IsInBand() const;

    private:
        ControlConfig myConfig;
        Pid::PidController myPid;
        bool myIsInBand = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_HEAT_REGULATOR_HPP
