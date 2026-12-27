#include "SimulatorStateProvider.hpp"

#include "Communication/SnapshotConverter.hpp"

namespace Simulator
{
    SimulatorStateProvider::SimulatorStateProvider(
        const HeatTreatFurnace::Control::Mailbox& aMailbox,
        const SimulationRunner& aRunner)
        : myMailbox(aMailbox)
        , myRunner(aRunner)
    {
    }

    HeatTreatFurnace::Communication::FurnaceStateData SimulatorStateProvider::GetCurrentState() const
    {
        HeatTreatFurnace::Communication::FurnaceStateData state;
        HeatTreatFurnace::Communication::FillState(myMailbox.GetSnapshot(), myRunner.GetTimeMs(), state);
        state.envTemp = Config::AMBIENT_TEMP;
        state.tempChange = myRunner.GetTempChange();
        state.isSimulator = true;
        state.simulatedFaults = myRunner.GetFaults();
        state.timeScale = myRunner.GetTimeScale();
        return state;
    }
}
