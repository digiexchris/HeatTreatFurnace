#ifndef HEATTREATFURNACE_PID_PID_CONTROLLER_HPP
#define HEATTREATFURNACE_PID_PID_CONTROLLER_HPP

#include "PidConfig.hpp"
#include "PidState.hpp"

#include <chrono>

namespace HeatTreatFurnace::Pid
{
    class PidController
    {
    public:
        explicit PidController(const PidConfig& aConfig);

        /// Uses the configured sample time
        float Compute(float aSetpoint, float aMeasured);
        float Compute(float aSetpoint, float aMeasured, std::chrono::milliseconds anElapsed);
        void Reset();
        void SetTunings(float aKp, float aKi, float aKd);
        void SetOutputLimits(float aMin, float aMax);
        void SetIntegralLimits(float aMin, float aMax);

    private:
        float PrivApplyDerivativeFilter(float aRawDerivative);
        float PrivClamp(float aValue, float aMin, float aMax);
        float PrivCompute(float aSetpoint, float aMeasured, float aSampleTimeMs);

        PidConfig myConfig;
        PidState myState;
    };
}

#endif // HEATTREATFURNACE_PID_PID_CONTROLLER_HPP
