#include "Control/ControlLoop.hpp"

#include <cmath>

namespace HeatTreatFurnace::Control
{
    namespace
    {
        constexpr float POWER_STEPS = static_cast<float>(SsrCommand::FULL_POWER) / 100.0F; ///< Per percent
    }

    ControlLoop::ControlLoop(IFurnaceIo& anIo, Mailbox& aMailbox, const ControlConfig& aConfig, const Pid::PidConfig& aPidConfig)
        : myIo(anIo),
          myMailbox(aMailbox),
          myConfig(aConfig),
          myMeter(aConfig),
          mySafety(aConfig),
          mySsrMonitor(aConfig),
          myRiseMonitor(aConfig),
          myMode(aConfig),
          myRegulator(aConfig, aPidConfig),
          mySelfTest(aConfig),
          myOutputs(anIo)
    {
        myIo.Configure(aConfig);
    }

    void ControlLoop::Restore(const SavedSafety& aSaved)
    {
        myMeter.SetCalibration(aSaved.calibration);

        if (aSaved.fault.code != FaultCode::None)
        {
            mySafety.Trip(aSaved.fault.code);
            myFaultRecord = aSaved.fault;
            myMode.OnFault();
        }
    }

    void ControlLoop::RestoreElements(const ElementBands& someBands)
    {
        if (myMeter.GetCalibration().isCalibrated)
        {
            myElements.Restore(someBands);
        }
    }

    bool ControlLoop::RestoreRun(const Furnace::Profile& aProfile, const RunPlace& aPlace)
    {
        return myMode.Restore(aProfile, aPlace);
    }

    void ControlLoop::Cycle(Millis anElapsed)
    {
        Readings readings = myIo.Read();
        const float rawCurrent = readings.current;
        const float rawOnCurrent = readings.ssr.onCurrent;
        readings.current = myMeter.ToAmps(rawCurrent);
        readings.peakCurrent = myMeter.ToAmps(readings.peakCurrent);
        readings.ssr.onCurrent = myMeter.ToAmps(rawOnCurrent);
        readings.ssr.offCurrent = myMeter.ToAmps(readings.ssr.offCurrent);
        // 40 to 70 Hz. Anything else is a bad measurement
        constexpr Micros MIN_MAINS_CYCLE{14286};
        constexpr Micros MAX_MAINS_CYCLE{25000};
        if ((readings.mainsCycle.count() >= MIN_MAINS_CYCLE.count()) && (readings.mainsCycle.count() <= MAX_MAINS_CYCLE.count()))
        {
            myMainsCycle = readings.mainsCycle;
        }

        PrivCheckSafety(readings, rawOnCurrent, anElapsed);
        myMode.UpdateLid(readings.isLidClosed, anElapsed);
        PrivHandleCommands(readings);

        if ((!readings.isK2Closed) && (myMode.IsChecking() || myMode.IsHeating() || myMode.IsPaused()))
        {
            // Switched off at the furnace
            myMode.Stop();
        }

        PrivUpdateSelfTest(readings, rawCurrent, anElapsed);
        const PowerRequest heating = PrivRegulate(readings, anElapsed);
        PowerRequest request = myMode.IsChecking() ? mySelfTest.GetRequest() : heating;
        request.ssr.mainsCycle = myMainsCycle;
        request.ssr.window = myConfig.ssrWindow;
        request.ssr.switchTime = myConfig.ssrSwitchTime;

        myOutputs.Apply(request, mySafety.IsPowerAllowed());
        PrivAddTotals(readings, anElapsed);
        PrivUpdateElements();
        PrivUpdateReport(readings);
        PrivPublish(readings);
        myIo.PulseWatchdog();
    }

    void ControlLoop::PrivCheckSafety(const Readings& aReadings, float aRawOnCurrent, Millis anElapsed)
    {
        const PowerRequest outputs = myOutputs.GetOutputs();
        const CurrentLimits limits = PrivGetLimits(aReadings);

        mySafety.Update(aReadings, outputs, limits, anElapsed);

        if (myMode.IsHeating() && outputs.closeK1 && aReadings.isK1Closed && aReadings.isK2Closed)
        {
            mySafety.Trip(mySsrMonitor.Update(aReadings.ssr, limits, anElapsed));
            if (aReadings.ssr.onChecks != myOnChecks)
            {
                myOnCurrent = aReadings.ssr.onCurrent;
                myMeter.Track(aRawOnCurrent);
                // Only what a working SSR and elements would give
                if ((myOnCurrent >= limits.minOn) && (myOnCurrent <= limits.maxOn))
                {
                    myElements.Track(aReadings.kilnTemp, myMeter.TakeZero(aRawOnCurrent), myMeter.GetFactor());
                }
            }
        }
        else
        {
            mySsrMonitor.Reset();
            myMeter.ResetAverage();
        }

        myOnChecks = aReadings.ssr.onChecks;
        PrivHandleFault(aReadings);
    }

    void ControlLoop::PrivHandleFault(const Readings& aReadings)
    {
        if (mySafety.HasFault() && (myMode.GetState() != State::Fault))
        {
            myFaultRecord.code = mySafety.GetFault();
            myFaultRecord.state = myMode.GetState();
            myFaultRecord.readings = aReadings;
            if (myMode.IsHeating() && (myFaultRecord.code == FaultCode::NoHeatingCurrent))
            {
                myFaultRecord.readings.current = aReadings.ssr.onCurrent;
            }
            else if (myMode.IsHeating() && (myFaultRecord.code == FaultCode::SsrStuckOn))
            {
                myFaultRecord.readings.current = aReadings.ssr.offCurrent;
            }
            else if (myFaultRecord.code == FaultCode::CurrentTooHigh)
            {
                myFaultRecord.readings.current = aReadings.peakCurrent;
            }
            else
            {
                // The current at this moment is the one that matters
            }
            myFaultRecord.targetTemp = myTarget.value_or(0.0F);
            myFaultRecord.segment = myMode.GetProgress().segment;
            myFaultRecord.outputs = myOutputs.GetOutputs();
            myFaultRecord.selfTestStep = myMode.IsChecking() ? PowerSelfTest::GetNumber(myLastTestStep) : PowerSelfTest::GetNumber(PowerSelfTest::Step::Idle);
            myFaultRecord.timeMs = 0;
            myMode.OnFault();
        }
    }

    void ControlLoop::PrivHandleCommands(const Readings& aReadings)
    {
        Command command;

        while (myMailbox.TakeCommand(command, myIncomingProfile))
        {
            Reply reply;
            reply.ticket = command.ticket;
            if (command.id == CommandId::ClearFault)
            {
                PrivClearFault(aReadings, reply);
            }
            else if (command.id == CommandId::CalibrateCurrent)
            {
                reply.result = PrivCalibrate(command);
            }
            else if (command.id == CommandId::LearnCurrent)
            {
                reply.result = PrivLearnCurrent();
            }
            else if (command.id == CommandId::Configure)
            {
                reply.result = PrivConfigure();
            }
            else
            {
                reply.result = myMode.Apply(command, &myIncomingProfile, aReadings.isK2Closed);
            }
            myMailbox.PostReply(reply);
        }
    }

    Result ControlLoop::PrivCalibrate(const Command& aCommand)
    {
        const bool isAllowed = (ModeController::GetAllowed(myMode.GetState()) & ToBit(CommandId::CalibrateCurrent)) != 0U;
        const float before = myMeter.GetCalibration().factor;
        const Result result = isAllowed ? myMeter.Calibrate(aCommand.current) : Result::NotAllowedNow;

        const float factor = myMeter.GetFactor();
        const float change = factor / before;

        if ((result == Result::Accepted) && std::isfinite(change))
        {
            myElements.Restart(factor);
            // So that the energy used before calibrating is right too
            myMode.ScaleUsage(static_cast<double>(change));
            myOnCurrent *= change;
        }

        return result;
    }

    Result ControlLoop::PrivLearnCurrent()
    {
        const bool isCalibrated = myMeter.GetCalibration().isCalibrated;
        if (isCalibrated)
        {
            // What this run measured before now may have been the old elements
            myElements.EndRun(0.0F);
            myElements.Restart(0.0F);
            myMeter.ForgetNormalCurrent();
        }
        return isCalibrated ? Result::Accepted : Result::NotAllowedNow;
    }

    CurrentLimits ControlLoop::PrivGetLimits(const Readings& aReadings) const
    {
        return myMeter.GetLimits(myElements.GetReference(aReadings.kilnTemp));
    }

    void ControlLoop::PrivUpdateElements()
    {
        const State state = myMode.GetState();
        const RunPlace place = myMode.GetRunner().GetPlace();
        const bool isHolding = state == State::ManualHolding;
        const std::uint32_t number = isHolding ? myMode.GetHoldNumber() : myMode.GetRunner().GetRunNumber();
        const bool isAnother = (isHolding != myIsMeasuringHold) || (number != myMeasuredRun);
        const bool isHoldOver = (state != State::ManualPaused) && (state != State::ManualChecking);
        const bool isRunOver = (!place.isInProgress) || place.isEnded;
        const bool isStoppedOver = myIsMeasuringHold ? isHoldOver : isRunOver;
        const bool isHeating = myMode.IsHeating();
        const bool isOver = isHeating ? isAnother : isStoppedOver;

        if (isHeating)
        {
            myIsMeasuringHold = isHolding;
            myMeasuredRun = number;
        }

        if (isOver && myElements.HasRun())
        {
            myElements.EndRun(myMeter.GetFactor());
        }
    }

    Result ControlLoop::PrivConfigure()
    {
        const std::optional<Measurements> measurements = myMailbox.TakeMeasurements();
        // Taken even if it's refused, to make room for the next ones
        const ControlSettings settings = myMailbox.TakeSettings();
        const bool isAllowed = (ModeController::GetAllowed(myMode.GetState()) & ToBit(CommandId::Configure)) != 0U;

        if (isAllowed)
        {
            // Nothing is heating, so these have nothing to remember
            myRegulator = HeatRegulator(settings.config, settings.pid);
            mySelfTest = PowerSelfTest(settings.config);
            myRiseMonitor = RiseMonitor(settings.config);

            myConfig = settings.config;
            myMeter.SetConfig(settings.config);
            mySafety.SetConfig(settings.config);
            mySsrMonitor.SetConfig(settings.config);
            myMode.SetConfig(settings.config);
            myIo.Configure(settings.config);

            // One that was never calibrated has nothing better than what's here
            if (measurements.has_value() && measurements->calibration.isCalibrated)
            {
                PrivReplace(*measurements);
            }
        }

        return isAllowed ? Result::Accepted : Result::NotAllowedNow;
    }

    void ControlLoop::PrivReplace(const Measurements& someMeasurements)
    {
        const float before = myMeter.GetCalibration().factor;
        Calibration calibration = someMeasurements.calibration;
        // Measured at every start, so this one is newer
        calibration.zero = myMeter.GetCalibration().zero;
        myMeter.SetCalibration(calibration);
        myElements.Replace(someMeasurements.bands);

        const float change = myMeter.GetCalibration().factor / before;
        if (std::isfinite(change))
        {
            myMode.ScaleUsage(static_cast<double>(change));
            myOnCurrent *= change;
        }
    }

    void ControlLoop::PrivClearFault(const Readings& aReadings, Reply& aReply)
    {
        aReply.result = Result::NotAllowedNow;

        if (mySafety.HasFault())
        {
            aReply.cause = mySafety.TryClear(aReadings);
            if (aReply.cause == FaultCode::None)
            {
                myMode.OnFaultCleared();
                aReply.result = Result::Accepted;
            }
            else
            {
                aReply.result = Result::FaultCausePresent;
            }
        }
    }

    void ControlLoop::PrivUpdateSelfTest(const Readings& aReadings, float aRawCurrent, Millis anElapsed)
    {
        if (myMode.IsChecking())
        {
            const PowerSelfTest::Step before = mySelfTest.GetStep();
            myLastTestStep = before;
            mySelfTest.Update(aReadings, myOutputs.GetOutputs(), PrivGetLimits(aReadings), anElapsed);

            if ((before == PowerSelfTest::Step::AllOff) && (mySelfTest.GetStep() == PowerSelfTest::Step::K1Blocks) &&
                (!myMeter.TrySetZero(aRawCurrent)))
            {
                mySafety.Trip(FaultCode::CurrentSensorZero);
                PrivHandleFault(aReadings);
            }
            else if (mySelfTest.GetStep() == PowerSelfTest::Step::Passed)
            {
                // A result is good for one start only
                mySelfTest.Reset();
                myOnCurrent = aReadings.current;
                myMode.OnCheckPassed();
            }
            else if (mySelfTest.GetStep() == PowerSelfTest::Step::Failed)
            {
                mySafety.Trip(mySelfTest.GetFault());
                PrivHandleFault(aReadings);
            }
            else
            {
                // Still testing
            }
        }
        else
        {
            mySelfTest.Reset();
        }
    }

    PowerRequest ControlLoop::PrivRegulate(const Readings& aReadings, Millis anElapsed)
    {
        PowerRequest request;
        myTarget = myMode.Update(anElapsed, aReadings.kilnTemp);

        if (myTarget.has_value() && aReadings.isK1Closed && aReadings.isK2Closed)
        {
            myPower = myRegulator.Update(*myTarget, aReadings.kilnTemp, anElapsed);
            request.ssr.mode = SsrMode::Regulate;
            request.ssr.power = static_cast<std::int32_t>(std::lround(myPower * POWER_STEPS));
        }
        else
        {
            myPower = 0.0F;
            myRegulator.Reset();
        }

        if (myRiseMonitor.Update(myTarget, aReadings.kilnTemp, myPower, anElapsed))
        {
            mySafety.Trip(FaultCode::KilnNotHeating);
            PrivHandleFault(aReadings);
        }

        request.closeK1 = myTarget.has_value();
        return request;
    }

    void ControlLoop::PrivAddTotals(const Readings& aReadings, Millis anElapsed)
    {
        constexpr double MS_PER_SECOND = 1000.0;
        const double seconds = static_cast<double>(anElapsed.count()) / MS_PER_SECOND;
        const double onSeconds = std::chrono::duration<double>(aReadings.ssr.onTime - myCountedOnTime).count();
        myCountedOnTime = aReadings.ssr.onTime;
        // The sensor's noise around zero isn't energy
        const bool hasCurrent = aReadings.isK1Closed && aReadings.isK2Closed && (myOnCurrent > myConfig.maxOffCurrent);
        // Until this temperature's current is in the table, the last measurement
        const float current = myElements.GetCurrent(aReadings.kilnTemp).value_or(myOnCurrent);
        const double charge = hasCurrent ? (static_cast<double>(current) * onSeconds) : 0.0;

        myTotals.time += anElapsed;
        myTotals.charge += charge;
        myTotals.power += static_cast<double>(myPower) * seconds;
        myMode.AddUsage(anElapsed, charge);
    }

    void ControlLoop::PrivUpdateReport(const Readings& aReadings)
    {
        constexpr Micros MIN_TIME{1'000'000};

        const SsrStatus& now = aReadings.ssr;
        const Micros time = now.windowsTime - myReportedSsr.windowsTime;

        if (!myMode.IsHeating())
        {
            // The window it stopped in isn't finished, so it's left out
            myReportedSsr = now;
            myReportedSsr.windowsOnTime = now.onTime;
        }
        else if (time.count() >= MIN_TIME.count())
        {
            myReport.number = NextCount(myReport.number);
            myReport.time = time;
            myReport.onTime = now.windowsOnTime - myReportedSsr.windowsOnTime;
            myReport.current = myOnCurrent;
            myReportedSsr = now;
        }
        else
        {
            // Too little to report yet
        }
    }

    void ControlLoop::PrivPublish(const Readings& aReadings)
    {
        const ProfileRunner& runner = myMode.GetRunner();
        if (runner.GetProfileNumber() != myPublishedProfile)
        {
            // Before the snapshot, so its number is never ahead of the profile
            myPublishedProfile = runner.GetProfileNumber();
            myMailbox.PublishProfile(runner.GetProfile());
        }

        const ProfileRunner::Progress progress = myMode.GetProgress();
        const State state = mySafety.HasFault() ? State::Fault : myMode.GetState();

        Snapshot snapshot;
        snapshot.isValid = true;
        snapshot.readings = aReadings;
        snapshot.profileName = progress.name;
        snapshot.segment = progress.segment;
        snapshot.placeSegment = progress.placeSegment;
        snapshot.segmentCount = progress.segmentCount;
        snapshot.segmentElapsed = progress.segmentElapsed;
        snapshot.profileElapsed = progress.profileElapsed;
        snapshot.stoppedAt = progress.stoppedAt;
        snapshot.profileLength = progress.profileLength;
        snapshot.targetTemp = myTarget.value_or(0.0F);
        snapshot.hasTarget = myTarget.has_value();
        snapshot.power = myPower;
        snapshot.elementCurrent = myMode.IsHeating() ? myOnCurrent : aReadings.current;
        snapshot.ssrReport = myReport;
        snapshot.allowed = ModeController::GetAvailable(state, aReadings.isK2Closed, myMode.IsLidClosed());
        snapshot.isLidSwitchFitted = myMode.IsLidSwitchFitted();
        snapshot.isLidClosed = myMode.IsLidClosed();
        snapshot.pauseTimeLeft = myMode.GetPauseTimeLeft();
        snapshot.hasLidTimedOut = myMode.HasLidTimedOut();
        snapshot.fault = mySafety.GetFault();
        snapshot.followingFault = mySafety.GetFollowingFault();
        snapshot.faultRecord = myFaultRecord;
        snapshot.totals = myTotals;
        snapshot.place = runner.GetPlace();
        snapshot.profileNumber = runner.GetProfileNumber();
        snapshot.runNumber = runner.GetRunNumber();
        snapshot.jumpNumber = runner.GetJumpNumber();
        snapshot.holdNumber = myMode.GetHoldNumber();
        snapshot.holdCharge = myMode.GetHoldCharge();
        snapshot.holdTime = myMode.GetHoldTime();
        snapshot.calibration = myMeter.GetCalibration();
        const std::optional<float> learned = myElements.GetCurrent(aReadings.kilnTemp);
        snapshot.elements = myElements.GetReport();
        snapshot.expectedCurrent = learned.value_or((myOnCurrent > 0.0F) ? myOnCurrent : snapshot.calibration.normalCurrent);
        snapshot.isLearningCurrent = snapshot.calibration.isCalibrated && myMode.IsHeating() && (!learned.has_value());
        snapshot.failedSsrChecks = mySsrMonitor.GetFailureCount();
        snapshot.state = state;
        snapshot.selfTestStep = mySelfTest.GetStep();
        snapshot.outputs = myOutputs.GetOutputs();
        snapshot.isWaitingForTemperature = myMode.IsWaiting();
        myMailbox.Publish(snapshot);
    }
}
