#ifndef HEATTREATFURNACE_CONTROL_CONTROL_LOOP_HPP
#define HEATTREATFURNACE_CONTROL_CONTROL_LOOP_HPP

#include "Control/ControlConfig.hpp"
#include "Control/CurrentMeter.hpp"
#include "Control/ElementTable.hpp"
#include "Control/HeatRegulator.hpp"
#include "Control/IFurnaceIo.hpp"
#include "Control/Mailbox.hpp"
#include "Control/ModeController.hpp"
#include "Control/OutputGate.hpp"
#include "Control/PowerSelfTest.hpp"
#include "Control/RiseMonitor.hpp"
#include "Control/SafetyMonitor.hpp"
#include "Control/SsrMonitor.hpp"

namespace HeatTreatFurnace::Control
{
    /// One control cycle: read, check, decide, act, report. Nothing about heating is remembered between cycles
    class ControlLoop
    {
    public:
        ControlLoop(IFurnaceIo& anIo, Mailbox& aMailbox, const ControlConfig& aConfig, const Pid::PidConfig& aPidConfig);

        /// Bring back a saved fault and calibration. Call before the first cycle
        void Restore(const SavedSafety& aSaved);
        /// Bring back the learned element current, after the calibration. Ignored without one
        void RestoreElements(const ElementBands& someBands);

        /// Bring back an interrupted run, so that Start resumes it. Call before the first cycle. Returns false if it isn't valid
        bool RestoreRun(const Furnace::Profile& aProfile, const RunPlace& aPlace);

        /// Run one cycle. Pass the real time since the last one
        void Cycle(Millis anElapsed);

    private:
        void PrivHandleCommands(const Readings& aReadings);
        void PrivCheckSafety(const Readings& aReadings, float aRawOnCurrent, Millis anElapsed);
        /// If a fault has just tripped, record what was happening and stop
        void PrivHandleFault(const Readings& aReadings);
        [[nodiscard]] Result PrivCalibrate(const Command& aCommand);
        [[nodiscard]] Result PrivLearnCurrent();
        [[nodiscard]] CurrentLimits PrivGetLimits(const Readings& aReadings) const;
        /// Tell the table when a run or manual hold is over, or another has begun
        void PrivUpdateElements();
        [[nodiscard]] Result PrivConfigure();
        /// Take the calibration and element current from a backup
        void PrivReplace(const Measurements& someMeasurements);
        void PrivClearFault(const Readings& aReadings, Reply& aReply);
        void PrivUpdateSelfTest(const Readings& aReadings, float aRawCurrent, Millis anElapsed);
        [[nodiscard]] PowerRequest PrivRegulate(const Readings& aReadings, Millis anElapsed);
        void PrivAddTotals(const Readings& aReadings, Millis anElapsed);
        void PrivUpdateReport(const Readings& aReadings);
        void PrivPublish(const Readings& aReadings);

        IFurnaceIo& myIo;
        Mailbox& myMailbox;
        ControlConfig myConfig;
        CurrentMeter myMeter;
        ElementTable myElements;
        SafetyMonitor mySafety;
        SsrMonitor mySsrMonitor;
        RiseMonitor myRiseMonitor;
        FaultRecord myFaultRecord;
        ModeController myMode;
        HeatRegulator myRegulator;
        PowerSelfTest mySelfTest;
        OutputGate myOutputs;
        Furnace::Profile myIncomingProfile;
        std::optional<float> myTarget;
        Totals myTotals;
        std::uint32_t myPublishedProfile = 0U; ///< Its number
        SsrReport myReport;
        SsrStatus myReportedSsr; ///< When the last report was made
        Micros myCountedOnTime{0}; ///< Already in the totals
        std::uint32_t myMeasuredRun = 0U; ///< Number of the run or hold that myElements is measuring
        bool myIsMeasuringHold = false;
        std::uint32_t myOnChecks = 0U; ///< Measurements already used
        Micros myMainsCycle{SsrCommand{}.mainsCycle};
        float myPower = 0.0F;
        float myOnCurrent = 0.0F; ///< Amps, last time the SSR was on
        PowerSelfTest::Step myLastTestStep = PowerSelfTest::Step::Idle;
    };
}

#endif // HEATTREATFURNACE_CONTROL_CONTROL_LOOP_HPP
