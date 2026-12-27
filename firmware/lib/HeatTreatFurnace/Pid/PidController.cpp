#include "Pid/PidController.hpp"

#include <algorithm>
#include <cmath>

namespace HeatTreatFurnace::Pid
{
    PidController::PidController(const PidConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    float PidController::Compute(float aSetpoint, float aMeasured)
    {
        return PrivCompute(aSetpoint, aMeasured, myConfig.sampleTimeMs);
    }

    float PidController::Compute(float aSetpoint, float aMeasured, std::chrono::milliseconds anElapsed)
    {
        return PrivCompute(aSetpoint, aMeasured, static_cast<float>(anElapsed.count()));
    }

    float PidController::PrivCompute(float aSetpoint, float aMeasured, float aSampleTimeMs)
    {
        const float sampleTimeMs = std::max(aSampleTimeMs, 1.0f);
        const float dtSeconds = sampleTimeMs / 1000.0f;
        const float error = aSetpoint - aMeasured;

        if (!myState.hasPrev)
        {
            myState.prevMeasured = aMeasured;
            myState.prevDerivative = 0.0f;
            myState.hasPrev = true;
        }

        const float measuredRate = (myState.prevMeasured - aMeasured) / dtSeconds;
        float rawDerivative = 0.0f;
        if (std::isfinite(measuredRate))
        {
            rawDerivative = measuredRate;
        }
        const float filteredDerivative = PrivApplyDerivativeFilter(rawDerivative);

        const float proportionalDerivative = (myConfig.kp * error) + (myConfig.kd * filteredDerivative);
        const float previousOutput = proportionalDerivative + (myConfig.ki * myState.integral);

        // Don't build up the integral in a direction the output can't follow
        const bool isSaturated = ((previousOutput >= myConfig.outputMax) && (error > 0.0f)) ||
                                 ((previousOutput <= myConfig.outputMin) && (error < 0.0f));
        if (!isSaturated)
        {
            myState.integral += error * dtSeconds;
        }
        myState.integral = PrivClamp(myState.integral, myConfig.integralMin, myConfig.integralMax);

        float output = proportionalDerivative + (myConfig.ki * myState.integral);

        output = PrivClamp(output, myConfig.outputMin, myConfig.outputMax);

        myState.prevMeasured = aMeasured;
        myState.prevDerivative = filteredDerivative;

        return output;
    }

    void PidController::Reset()
    {
        myState = PidState{};
    }

    void PidController::SetTunings(float aKp, float aKi, float aKd)
    {
        myConfig.kp = aKp;
        myConfig.ki = aKi;
        myConfig.kd = aKd;
    }

    void PidController::SetOutputLimits(float aMin, float aMax)
    {
        myConfig.outputMin = aMin;
        myConfig.outputMax = aMax;
    }

    void PidController::SetIntegralLimits(float aMin, float aMax)
    {
        myConfig.integralMin = aMin;
        myConfig.integralMax = aMax;
    }

    float PidController::PrivApplyDerivativeFilter(float aRawDerivative)
    {
        const float coeff = PrivClamp(myConfig.derivativeFilterCoeff, 0.0f, 1.0f);
        return (coeff * aRawDerivative) + ((1.0f - coeff) * myState.prevDerivative);
    }

    float PidController::PrivClamp(float aValue, float aMin, float aMax)
    {
        return std::clamp(aValue, aMin, aMax);
    }
}
