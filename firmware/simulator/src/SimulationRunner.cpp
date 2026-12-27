#include "SimulationRunner.hpp"

#include <algorithm>
#include <cmath>

namespace Simulator
{
    namespace
    {
        HeatTreatFurnace::Pid::PidConfig MakePidConfig()
        {
            HeatTreatFurnace::Pid::PidConfig config;
            config.kp = Config::PID_KP;
            config.ki = Config::PID_KI;
            config.kd = Config::PID_KD;
            config.integralMin = -Config::PID_INTEGRAL_LIMIT;
            config.integralMax = Config::PID_INTEGRAL_LIMIT;
            return config;
        }
    }

    SimulationRunner::SimulationRunner(HeatTreatFurnace::Control::Mailbox& aMailbox, int64_t aStartTimeMs)
        : myLoop(myFurnace, aMailbox, HeatTreatFurnace::Control::ControlConfig{}, MakePidConfig())
        , myTimeMs(aStartTimeMs)
    {
    }

    void SimulationRunner::Tick()
    {
        constexpr Millis CYCLE{Config::TICK_INTERVAL_MS};

        myDueCycles += myTimeScale;
        while (myDueCycles >= 1.0f)
        {
            myDueCycles -= 1.0f;
            myFurnace.Advance(CYCLE);
            myLoop.Cycle(CYCLE);
            myTimeMs += CYCLE.count();
        }
    }

    void SimulationRunner::SetTimeScale(float aScale)
    {
        if (std::isfinite(aScale))
        {
            myTimeScale = std::clamp(aScale, Config::MIN_TIME_SCALE, Config::MAX_TIME_SCALE);
        }
    }

    void SimulationRunner::PressButton(bool anIsOn)
    {
        myFurnace.PressButton(anIsOn);
    }

    void SimulationRunner::SetFault(::Furnace::SimulatedFault aFault, bool anIsActive)
    {
        myFurnace.SetFault(aFault, anIsActive);
    }

    void SimulationRunner::Restore(const HeatTreatFurnace::Control::SavedSafety& aSaved)
    {
        myLoop.Restore(aSaved);
    }
}
