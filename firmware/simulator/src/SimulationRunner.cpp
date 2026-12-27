#include "SimulationRunner.hpp"

#include <algorithm>
#include <cmath>

namespace Simulator
{
    void SimulationRunner::Start(
        HeatTreatFurnace::Control::Mailbox& aMailbox,
        const HeatTreatFurnace::Control::ControlSettings& someSettings,
        int64_t aStartTimeMs)
    {
        myLoop.emplace(myFurnace, aMailbox, someSettings.config, someSettings.pid);
        myTimeMs = std::max(myTimeMs, aStartTimeMs);
    }

    void SimulationRunner::RunWithoutFirmware(Millis aTime)
    {
        constexpr Millis STEP{Config::TICK_INTERVAL_MS};

        myLoop.reset();
        myFurnace.SetSsr(HeatTreatFurnace::Control::SsrCommand{});
        myFurnace.SetK1(false);
        myFurnace.SetK2Hold(false);
        for (Millis time{0}; time < aTime; time += STEP)
        {
            myFurnace.Advance(STEP);
        }
        myTimeMs += aTime.count();
    }

    void SimulationRunner::Tick()
    {
        constexpr Millis CYCLE{Config::TICK_INTERVAL_MS};

        myDueCycles += myTimeScale;
        while (myDueCycles >= 1.0f)
        {
            myDueCycles -= 1.0f;
            myFurnace.Advance(CYCLE);
            myLoop->Cycle(CYCLE);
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

    void SimulationRunner::SetLid(bool anIsOpen)
    {
        myFurnace.SetLid(anIsOpen);
    }

    void SimulationRunner::SetFault(::Furnace::SimulatedFault aFault, bool anIsActive)
    {
        myFurnace.SetFault(aFault, anIsActive);
    }

    void SimulationRunner::AddState(HeatTreatFurnace::Communication::FurnaceStateData& aState) const
    {
        aState.envTemp = Config::AMBIENT_TEMP;
        aState.isSimulator = true;
        aState.simulatedFaults = myFurnace.GetFaults();
        aState.timeScale = myTimeScale;
    }
}
