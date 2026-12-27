#include "Control/ControlLoop.hpp"

namespace HeatTreatFurnace::Control
{
    ControlLoop::ControlLoop(IFurnaceIo& anIo, Mailbox& aMailbox, const ControlConfig& aConfig, const Pid::PidConfig& aPidConfig)
        : myIo(anIo),
          myMailbox(aMailbox),
          mySafety(aConfig),
          myMode(aConfig),
          myRegulator(aConfig, aPidConfig),
          myModulator(aConfig.ssrWindow),
          mySelfTest(aConfig),
          myOutputs(anIo)
    {
    }

    void ControlLoop::Cycle(Millis anElapsed)
    {
        const Readings readings = myIo.Read();

        mySafety.Update(readings);
        if (mySafety.HasFault())
        {
            myMode.OnFault();
        }

        PrivHandleCommands(readings);

        if ((!readings.isK2Closed) && (myMode.IsChecking() || myMode.IsHeating()))
        {
            // Switched off at the furnace
            myMode.Stop();
        }

        PrivUpdateSelfTest(readings, anElapsed);
        const PowerRequest heating = PrivRegulate(readings, anElapsed);
        const PowerRequest request = myMode.IsChecking() ? mySelfTest.GetRequest() : heating;

        myOutputs.Apply(request, !mySafety.HasFault());
        PrivPublish(readings);
        myIo.PulseWatchdog();
    }

    void ControlLoop::PrivHandleCommands(const Readings& aReadings)
    {
        Command command;

        while (myMailbox.TakeCommand(command, myIncomingProfile))
        {
            Reply reply;
            reply.ticket = command.ticket;
            reply.result = (command.id == CommandId::ClearFault)
                               ? PrivClearFault(aReadings)
                               : myMode.Apply(command, &myIncomingProfile, aReadings.isK2Closed);
            myMailbox.PostReply(reply);
        }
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

    void ControlLoop::PrivUpdateSelfTest(const Readings& aReadings, Millis anElapsed)
    {
        if (myMode.IsChecking())
        {
            mySelfTest.Update(aReadings, myOutputs.GetOutputs(), anElapsed);

            if (mySelfTest.GetStep() == PowerSelfTest::Step::Passed)
            {
                // A result is good for one start only
                mySelfTest.Reset();
                myMode.OnCheckPassed(aReadings.kilnTemp);
            }
            else if (mySelfTest.GetStep() == PowerSelfTest::Step::Failed)
            {
                mySafety.Trip(mySelfTest.GetFault());
                myMode.OnFault();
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

        request.closeK1 = myTarget.has_value();
        return request;
    }

    void ControlLoop::PrivPublish(const Readings& aReadings)
    {
        const ProfileRunner::Progress progress = myMode.GetProgress();
        const State state = mySafety.HasFault() ? State::Fault : myMode.GetState();

        Snapshot snapshot;
        snapshot.readings = aReadings;
        snapshot.programName = progress.name;
        snapshot.segment = progress.segment;
        snapshot.segmentCount = progress.segmentCount;
        snapshot.segmentElapsed = progress.segmentElapsed;
        snapshot.targetTemp = myTarget.value_or(0.0F);
        snapshot.hasTarget = myTarget.has_value();
        snapshot.power = myPower;
        snapshot.allowed = ModeController::GetAllowed(state);
        snapshot.fault = mySafety.GetFault();
        snapshot.state = state;
        snapshot.selfTestStep = mySelfTest.GetStep();
        snapshot.outputs = myOutputs.GetOutputs();
        snapshot.isWaitingForTemperature = (state == State::ProfileRunning) && (!myRegulator.IsInBand());
        myMailbox.Publish(snapshot);
    }
}
