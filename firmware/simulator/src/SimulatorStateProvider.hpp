#pragma once

#include "Communication/IStateProvider.hpp"
#include "Control/Mailbox.hpp"
#include "SimulationRunner.hpp"

namespace Simulator
{
    /// Adds simulated time, the environment, and the simulator settings to the control snapshot
    class SimulatorStateProvider : public HeatTreatFurnace::Communication::IStateProvider
    {
    public:
        SimulatorStateProvider(const HeatTreatFurnace::Control::Mailbox& aMailbox, const SimulationRunner& aRunner);

        HeatTreatFurnace::Communication::FurnaceStateData GetCurrentState() const override;

    private:
        const HeatTreatFurnace::Control::Mailbox& myMailbox;
        const SimulationRunner& myRunner;
    };
}
