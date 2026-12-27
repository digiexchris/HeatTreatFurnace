#ifndef HEATTREATFURNACE_PID_PID_STATE_HPP
#define HEATTREATFURNACE_PID_PID_STATE_HPP

namespace HeatTreatFurnace::Pid
{
    struct PidState
    {
        float integral = 0.0f;
        float prevMeasured = 0.0f;
        float prevDerivative = 0.0f;
        bool hasPrev = false;
    };
}

#endif // HEATTREATFURNACE_PID_PID_STATE_HPP
