#include "Control/ControlLoop.hpp"

namespace HeatTreatFurnace::Control
{
    ControlLoop::ControlLoop(IFurnaceIo& anIo, Mailbox& aMailbox, const ControlConfig& aConfig, const Pid::PidConfig& aPidConfig)
        : myIo(anIo),
          myMailbox(aMailbox),
          myMeter(aConfig),
          mySafety(aConfig),
          mySsrMonitor(aConfig),
          myRiseMonitor(aConfig),
          myMode(aConfig),
          myRegulator(aConfig, aPidConfig),
          myModulator(aConfig.ssrWindow),
          mySelfTest(aConfig),
          myOutputs(anIo)
    {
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

    bool ControlLoop::RestoreRun(const Furnace::Profile& aProfile, const RunPlace& aPlace)
    {
        return myMode.Restore(aProfile, aPlace);
    }

    void ControlLoop::Cycle(Millis anElapsed)
    {
        Readings readings = myIo.Read();
        const float rawCurrent = readings.current;
        readings.current = myMeter.ToAmps(rawCurrent);

        PrivCheckSafety(readings, rawCurrent, anElapsed);
        myMode.UpdateLid(readings.isLidClosed, anElapsed);
        PrivHandleCommands(readings);

        if ((!readings.isK2Closed) && (myMode.IsChecking() || myMode.IsHeating() || myMode.IsPaused()))
        {
            // Switched off at the furnace
            myMode.Stop();
        }

        PrivUpdateSelfTest(readings, rawCurrent, anElapsed);
        const PowerRequest heating = PrivRegulate(readings, anElapsed);
        const PowerRequest request = myMode.IsChecking() ? mySelfTest.GetRequest() : heating;

        myOutputs.Apply(request, mySafety.IsPowerAllowed());
        PrivAddTotals(readings, anElapsed);
        PrivPublish(readings);
        myIo.PulseWatchdog();
    }

    void ControlLoop::PrivCheckSafety(const Readings& aReadings, float aRawCurrent, Millis anElapsed)
    {
        const PowerRequest outputs = myOutputs.GetOutputs();
        const CurrentLimits limits = myMeter.GetLimits();

        mySafety.Update(aReadings, outputs, limits, anElapsed);

        if (myMode.IsHeating() && outputs.closeK1 && aReadings.isK1Closed && aReadings.isK2Closed)
        {
            mySafety.Trip(mySsrMonitor.Update(aReadings.current, outputs.ssrOn, limits, anElapsed));
            myMeter.Track(aRawCurrent, outputs.ssrOn, anElapsed);
        }
        else
        {
            mySsrMonitor.Reset();
            myMeter.ResetAverage();
        }

        PrivHandleFault(aReadings);
    }

    void ControlLoop::PrivHandleFault(const Readings& aReadings)
    {
        if (mySafety.HasFault() && (myMode.GetState() != State::Fault))
        {
            myFaultRecord.code = mySafety.GetFault();
            myFaultRecord.state = myMode.GetState();
            myFaultRecord.readings = aReadings;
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
                reply.result = PrivClearFault(aReadings);
            }
            else if (command.id == CommandId::CalibrateCurrent)
            {
                reply.result = PrivCalibrate(command);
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
        return isAllowed ? myMeter.Calibrate(aCommand.current) : Result::NotAllowedNow;
    }

    Result ControlLoop::PrivConfigure()
    {
        // Taken even if it's refused, to make room for the next ones
        const ControlSettings settings = myMailbox.TakeSettings();
        const bool isAllowed = (ModeController::GetAllowed(myMode.GetState()) & ToBit(CommandId::Configure)) != 0U;

        if (isAllowed)
        {
            // Nothing is heating, so these have nothing to remember
            myRegulator = HeatRegulator(settings.config, settings.pid);
            myModulator = SsrModulator(settings.config.ssrWindow);
            mySelfTest = PowerSelfTest(settings.config);
            myRiseMonitor = RiseMonitor(settings.config);

            myMeter.SetConfig(settings.config);
            mySafety.SetConfig(settings.config);
            mySsrMonitor.SetConfig(settings.config);
            myMode.SetConfig(settings.config);
        }

        return isAllowed ? Result::Accepted : Result::NotAllowedNow;
    }

    Result ControlLoop::PrivClearFault(const Readings& aReadings)
    {
        Result result = Result::NotAllowedNow;

        if (mySafety.HasFault())
        {
            if (mySafety.TryClear(aReadings))
            {
                myMode.OnFaultCleared();
                result = Result::Accepted;
            }
            else
            {
                result = Result::FaultCausePresent;
            }
        }

        return result;
    }

    void ControlLoop::PrivUpdateSelfTest(const Readings& aReadings, float aRawCurrent, Millis anElapsed)
    {
        if (myMode.IsChecking())
        {
            const PowerSelfTest::Step before = mySelfTest.GetStep();
            myLastTestStep = before;
            mySelfTest.Update(aReadings, myOutputs.GetOutputs(), myMeter.GetLimits(), anElapsed);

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
        myTarget = myMode.Update(myRegulator.IsInBand() ? anElapsed : Millis{0});

        if (myTarget.has_value() && aReadings.isK1Closed && aReadings.isK2Closed)
        {
            myPower = myRegulator.Update(*myTarget, aReadings.kilnTemp, anElapsed);
            request.ssrOn = myModulator.Update(myPower, anElapsed);
        }
        else
        {
            myPower = 0.0F;
            myRegulator.Reset();
            myModulator.Reset();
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
        // The sensor's noise around zero isn't energy
        const bool hasCurrent = aReadings.current > myMeter.GetLimits().maxOff;
        const double charge = hasCurrent ? (static_cast<double>(aReadings.current) * seconds) : 0.0;

        myTotals.time += anElapsed;
        myTotals.charge += charge;
        myTotals.power += static_cast<double>(myPower) * seconds;
        myMode.AddUsage(anElapsed, charge, !myRegulator.IsInBand());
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
        snapshot.failedSsrChecks = mySsrMonitor.GetFailureCount();
        snapshot.state = state;
        snapshot.selfTestStep = mySelfTest.GetStep();
        snapshot.outputs = myOutputs.GetOutputs();
        snapshot.isWaitingForTemperature = (state == State::ProfileRunning) && (!myRegulator.IsInBand());
        myMailbox.Publish(snapshot);
    }
}
