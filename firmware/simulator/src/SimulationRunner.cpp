#include "SimulationRunner.hpp"

#include <algorithm>
#include <cmath>

namespace Simulator
{
    SimulationRunner::SimulationRunner()
        : myTimeMs(std::chrono::duration_cast<Millis>(std::chrono::system_clock::now().time_since_epoch()).count())
    {
    }

    void SimulationRunner::Start(
        HeatTreatFurnace::Control::Mailbox& aMailbox,
        const HeatTreatFurnace::Control::ControlSettings& someSettings)
    {
        myLoop.emplace(myFurnace, aMailbox, someSettings.config, someSettings.pid);
        myUptime = Millis{0};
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
            myUptime += CYCLE;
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

    void SimulationRunner::SetInternet(bool anIsConnected)
    {
        myHasInternet = anIsConnected;
    }

    std::optional<int64_t> SimulationRunner::GetInternetTimeMs() const
    {
        return myHasInternet ? std::optional(myTimeMs) : std::nullopt;
    }

    void SimulationRunner::SetFault(::Furnace::SimulatedFault aFault, bool anIsActive)
    {
        myFurnace.SetFault(aFault, anIsActive);
    }

    void SimulationRunner::SetCondition(::Furnace::SimulatedCondition aCondition, float aValue)
    {
        myFurnace.SetCondition(aCondition, aValue);
    }

    void SimulationRunner::AddState(HeatTreatFurnace::Communication::FurnaceStateData& aState) const
    {
        aState.isSimulator = true;
        aState.hasSimulatedInternet = myHasInternet;
        aState.simulatedFaults = myFurnace.GetFaults();
        for (size_t i = 0; i < Config::CONDITIONS.size(); ++i)
        {
            aState.simulatedConditions.push_back(myFurnace.GetCondition(static_cast<::Furnace::SimulatedCondition>(i)));
        }
        aState.timeScale = myTimeScale;
    }
}
