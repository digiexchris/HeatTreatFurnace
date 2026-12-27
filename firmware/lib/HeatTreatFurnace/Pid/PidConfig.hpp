#ifndef HEATTREATFURNACE_PID_PID_CONFIG_HPP
#define HEATTREATFURNACE_PID_PID_CONFIG_HPP

namespace HeatTreatFurnace::Pid
{
    struct PidConfig
    {
        float kp = 2.0f;
        float ki = 0.01f;
        float kd = 50.0f;
        float outputMin = 0.0f;
        float outputMax = 100.0f;
        float integralMin = -10000.0f;
        float integralMax = 10000.0f;
        float derivativeFilterCoeff = 0.2f;
        float sampleTimeMs = 1000.0f;
    };
}

#endif // HEATTREATFURNACE_PID_PID_CONFIG_HPP
