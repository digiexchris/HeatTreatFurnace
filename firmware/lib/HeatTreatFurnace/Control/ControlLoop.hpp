#ifndef HEATTREATFURNACE_CONTROL_CONTROL_LOOP_HPP
#define HEATTREATFURNACE_CONTROL_CONTROL_LOOP_HPP

#include "Control/ControlConfig.hpp"
#include "Control/HeatRegulator.hpp"
#include "Control/IFurnaceIo.hpp"
#include "Control/Mailbox.hpp"
#include "Control/ModeController.hpp"
#include "Control/OutputGate.hpp"
#include "Control/PowerSelfTest.hpp"
#include "Control/SafetyMonitor.hpp"
#include "Control/SsrModulator.hpp"

namespace HeatTreatFurnace::Control
{
    /// One control cycle: read, check, decide, act, report. Nothing about heating is remembered between cycles
    class ControlLoop
    {
    public:
        ControlLoop(IFurnaceIo& anIo, Mailbox& aMailbox, const ControlConfig& aConfig, const Pid::PidConfig& aPidConfig);

        /// Run one cycle. Pass the real time since the last one
        void Cycle(Millis anElapsed);

    private:
        void PrivHandleCommands(const Readings& aReadings);
        [[nodiscard]] Result PrivClearFault(const Readings& aReadings);
        void PrivUpdateSelfTest(const Readings& aReadings, Millis anElapsed);
        [[nodiscard]] PowerRequest PrivRegulate(const Readings& aReadings, Millis anElapsed);
        void PrivPublish(const Readings& aReadings);

        IFurnaceIo& myIo;
        Mailbox& myMailbox;
        SafetyMonitor mySafety;
        ModeController myMode;
        HeatRegulator myRegulator;
        SsrModulator myModulator;
        PowerSelfTest mySelfTest;
        OutputGate myOutputs;
        Furnace::Profile myIncomingProfile;
        std::optional<float> myTarget;
        float myPower = 0.0F;
    };
}

#endif // HEATTREATFURNACE_CONTROL_CONTROL_LOOP_HPP
