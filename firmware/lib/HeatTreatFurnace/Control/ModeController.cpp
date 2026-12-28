#include "Control/ModeController.hpp"

#include "Text/Counting.hpp"

#include <etl/algorithm.h>

#include <cmath>

namespace HeatTreatFurnace::Control
{
    ModeController::ModeController(const ControlConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    void ModeController::SetConfig(const ControlConfig& aConfig)
    {
        myConfig = aConfig;
    }

    bool ModeController::Restore(const Furnace::Profile& aProfile, const RunPlace& aPlace)
    {
        bool isRestored = PrivIsProfileValid(aProfile);
        if (isRestored)
        {
            isRestored = myRunner.Restore(aProfile, aPlace);
        }
        return isRestored;
    }

    CommandSet ModeController::GetAllowed(State aState)
    {
        constexpr CommandSet LOAD = ToBit(CommandId::Load);
        constexpr CommandSet CLEAR = ToBit(CommandId::Clear);
        constexpr CommandSet START = ToBit(CommandId::Start);
        constexpr CommandSet SET_TEMP = ToBit(CommandId::SetTemp);
        constexpr CommandSet JUMP = ToBit(CommandId::Jump);
        constexpr CommandSet CONFIGURE = ToBit(CommandId::Configure);
        constexpr CommandSet STOP_OFF = ToBit(CommandId::Stop) | ToBit(CommandId::Off) | ToBit(CommandId::LearnCurrent);
        constexpr CommandSet ALWAYS = STOP_OFF | ToBit(CommandId::SelectProfile) | ToBit(CommandId::SelectManual);

        CommandSet allowed = 0U;

        switch (aState)
        {
        case State::Off:
        case State::ProfileEmpty:
            allowed = ALWAYS | LOAD | CONFIGURE;
            break;
        case State::ProfileReady:
        case State::ProfileStopped:
        case State::ProfileCompleted:
            allowed = ALWAYS | LOAD | CLEAR | START | JUMP | CONFIGURE;
            break;
        case State::ProfileChecking:
        case State::ManualPaused:
            allowed = ALWAYS;
            break;
        case State::ProfilePaused:
            allowed = ALWAYS | JUMP;
            break;
        case State::ProfileRunning:
            allowed = ALWAYS | JUMP | ToBit(CommandId::CalibrateCurrent);
            break;
        case State::ManualIdle:
            allowed = ALWAYS | LOAD | SET_TEMP | CONFIGURE;
            break;
        case State::ManualChecking:
            allowed = ALWAYS | SET_TEMP;
            break;
        case State::ManualHolding:
            allowed = ALWAYS | SET_TEMP | ToBit(CommandId::CalibrateCurrent);
            break;
        case State::Fault:
            allowed = STOP_OFF | ToBit(CommandId::ClearFault) | CONFIGURE;
            break;
        default:
            break;
        }

        return allowed;
    }

    CommandSet ModeController::GetAvailable(State aState, bool anIsK2Closed, bool anIsLidClosed)
    {
        CommandSet blocked = 0U;
        if ((!anIsK2Closed) || (!anIsLidClosed))
        {
            // Changing the target of a hold that's already heating doesn't start anything
            blocked = ToBit(CommandId::Start) | ((aState == State::ManualIdle) ? ToBit(CommandId::SetTemp) : 0U);
        }
        return GetAllowed(aState) & ~blocked;
    }

    Result ModeController::Apply(const Command& aCommand, const Furnace::Profile* aProfile, bool anIsK2Closed)
    {
        const bool isAllowed = (GetAllowed(myState) & ToBit(aCommand.id)) != 0U;
        Result result = Result::Accepted;

        if (!isAllowed)
        {
            result = (myState == State::Fault) ? Result::FaultActive : Result::NotAllowedNow;
        }
        else if ((GetAvailable(myState, anIsK2Closed, true) & ToBit(aCommand.id)) == 0U)
        {
            result = Result::SwitchedOffAtFurnace;
        }
        else if ((GetAvailable(myState, true, myIsLidClosed) & ToBit(aCommand.id)) == 0U)
        {
            result = Result::LidOpen;
        }
        else
        {
            myHasLidTimedOut = false;
            switch (aCommand.id)
            {
            case CommandId::Load:
                result = PrivLoad(aProfile);
                break;
            case CommandId::Clear:
                myRunner.Clear();
                myState = State::ProfileEmpty;
                break;
            case CommandId::Start:
                result = PrivStart();
                break;
            case CommandId::Jump:
                result = PrivJump(aCommand.seconds);
                break;
            case CommandId::SetTemp:
                result = PrivSetTemp(aCommand.targetTemp);
                break;
            case CommandId::Stop:
                Stop();
                break;
            case CommandId::Off:
                // Off has no effect on a fault
                myState = (myState == State::Fault) ? State::Fault : State::Off;
                break;
            case CommandId::SelectProfile:
                PrivSelectProfile();
                break;
            case CommandId::SelectManual:
                myState = PrivIsManualState(myState) ? myState : State::ManualIdle;
                break;
            case CommandId::None:
            case CommandId::ClearFault:
            case CommandId::CalibrateCurrent:
            case CommandId::LearnCurrent:
            case CommandId::Configure:
            default:
                result = Result::NotAllowedNow;
                break;
            }
        }

        return result;
    }

    void ModeController::UpdateLid(bool anIsClosed, Millis anElapsed)
    {
        myIsLidClosed = anIsClosed || (!myConfig.isLidSwitchFitted);
        myLidClosedTime = myIsLidClosed ? (myLidClosedTime + anElapsed) : Millis{0};

        if (myLidClosedTime.count() >= myConfig.lidCloseDelay.count())
        {
            myLidClosedTime = myConfig.lidCloseDelay;
            myLidOpenTime = Millis{0};
            if (IsPaused())
            {
                myState = (myState == State::ProfilePaused) ? State::ProfileChecking : State::ManualChecking;
            }
        }
        else
        {
            // Just closed counts as open, so that a chattering switch can't restart the limit
            myLidOpenTime += anElapsed;
            if (!myIsLidClosed)
            {
                PrivPause();
            }
            if (IsPaused() && (myLidOpenTime.count() >= myConfig.lidOpenLimit.count()))
            {
                Stop();
                myHasLidTimedOut = true;
            }
        }
    }

    void ModeController::PrivPause()
    {
        switch (myState)
        {
        case State::ProfileRunning:
            myStateBeforeCheck = State::ProfileStopped;
            myState = State::ProfilePaused;
            break;
        case State::ProfileChecking:
            myState = State::ProfilePaused;
            break;
        case State::ManualHolding:
            myIsHoldPaused = true;
            myState = State::ManualPaused;
            break;
        case State::ManualChecking:
            myState = State::ManualPaused;
            break;
        case State::Off:
        case State::ProfileEmpty:
        case State::ProfileReady:
        case State::ProfilePaused:
        case State::ProfileStopped:
        case State::ProfileCompleted:
        case State::ManualIdle:
        case State::ManualPaused:
        case State::Fault:
        default:
            // Nothing to pause
            break;
        }
    }

    bool ModeController::IsLidSwitchFitted() const
    {
        return myConfig.isLidSwitchFitted;
    }

    bool ModeController::IsLidClosed() const
    {
        return myIsLidClosed;
    }

    bool ModeController::IsPaused() const
    {
        return (myState == State::ProfilePaused) || (myState == State::ManualPaused);
    }

    Millis ModeController::GetPauseTimeLeft() const
    {
        const Millis left = myConfig.lidOpenLimit - myLidOpenTime;
        return IsPaused() ? etl::max(left, Millis{0}) : Millis{0};
    }

    bool ModeController::HasLidTimedOut() const
    {
        return myHasLidTimedOut;
    }

    void ModeController::OnCheckPassed()
    {
        if (myState == State::ManualChecking)
        {
            myState = State::ManualHolding;
            if (!myIsHoldPaused)
            {
                myHoldCharge = 0.0;
                myHoldTime = Millis{0};
                myHoldNumber = Text::Next(myHoldNumber);
            }
            myIsHoldPaused = false;
        }
        else if (myState == State::ProfileChecking)
        {
            myRunner.Begin();
            myState = State::ProfileRunning;
        }
        else
        {
            // The check was cancelled
        }
    }

    void ModeController::OnFault()
    {
        myState = State::Fault;
    }

    void ModeController::OnFaultCleared()
    {
        myState = State::Off;
    }

    void ModeController::Stop()
    {
        switch (myState)
        {
        case State::ProfileChecking:
        case State::ProfilePaused:
            myState = myStateBeforeCheck;
            break;
        case State::ProfileRunning:
            myState = State::ProfileStopped;
            break;
        case State::ManualChecking:
        case State::ManualHolding:
        case State::ManualPaused:
            myState = State::ManualIdle;
            break;
        case State::Off:
        case State::ProfileEmpty:
        case State::ProfileReady:
        case State::ProfileStopped:
        case State::ProfileCompleted:
        case State::ManualIdle:
        case State::Fault:
        default:
            // Nothing to stop
            break;
        }
    }

    std::optional<float> ModeController::Update(Millis anElapsed, float aKilnTemp)
    {
        std::optional<float> target;

        if (myState == State::ManualHolding)
        {
            target = myManualTarget;
        }
        else if (myState == State::ProfileRunning)
        {
            PrivUpdateWaiting(aKilnTemp);
            const float profileTarget = myRunner.Advance(myIsWaiting ? Millis{0} : anElapsed);
            if (myRunner.IsCompleted())
            {
                myState = State::ProfileCompleted;
            }
            else
            {
                target = profileTarget;
            }
        }
        else
        {
            // Every other state has no target, so no heat
        }

        // A run always begins by waiting, unless the kiln is already close enough
        myIsWaiting = myIsWaiting || (myState != State::ProfileRunning);

        return target;
    }

    void ModeController::PrivUpdateWaiting(float aKilnTemp)
    {
        const float width = myRunner.GetProfile().waitWithin.value_or(myConfig.profileWait);
        const float margin = myIsWaiting ? 0.0F : myConfig.bandMargin;
        // A width of 0 means never wait
        myIsWaiting = (width > 0.0F) && (std::fabs(myRunner.GetTarget() - aKilnTemp) > (width + margin));
    }

    bool ModeController::IsWaiting() const
    {
        return (myState == State::ProfileRunning) && myIsWaiting;
    }

    State ModeController::GetState() const
    {
        return myState;
    }

    bool ModeController::IsChecking() const
    {
        return (myState == State::ProfileChecking) || (myState == State::ManualChecking);
    }

    bool ModeController::IsHeating() const
    {
        return (myState == State::ProfileRunning) || (myState == State::ManualHolding);
    }

    ProfileRunner::Progress ModeController::GetProgress() const
    {
        return myRunner.GetProgress();
    }

    const ProfileRunner& ModeController::GetRunner() const&
    {
        return myRunner;
    }

    void ModeController::AddUsage(Millis anElapsed, double aCharge)
    {
        const bool isProfileActive = (myState == State::ProfileRunning) || (myState == State::ProfilePaused) || (myState == State::ProfileChecking);
        if (isProfileActive)
        {
            const bool isRunning = myState == State::ProfileRunning;
            myRunner.AddRunTime(anElapsed, isRunning && myIsWaiting);
        }
        else
        {
            myRunner.AddStoppedTime(anElapsed);
        }

        if (myState == State::ProfileRunning)
        {
            myRunner.AddCharge(aCharge);
        }
        if ((myState == State::ManualHolding) || (myIsHoldPaused && ((myState == State::ManualPaused) || (myState == State::ManualChecking))))
        {
            myHoldTime += anElapsed;
            myHoldCharge += (myState == State::ManualHolding) ? aCharge : 0.0;
        }
    }

    void ModeController::ScaleUsage(double aFactor)
    {
        myRunner.ScaleCharge(aFactor);
        myHoldCharge *= aFactor;
    }

    Millis ModeController::GetHoldTime() const
    {
        return myHoldTime;
    }

    double ModeController::GetHoldCharge() const
    {
        return myHoldCharge;
    }

    std::uint32_t ModeController::GetHoldNumber() const
    {
        return myHoldNumber;
    }

    bool ModeController::IsManual() const
    {
        return PrivIsManualState(myState);
    }

    Result ModeController::PrivLoad(const Furnace::Profile* aProfile)
    {
        const bool isValid = (aProfile != nullptr) && PrivIsProfileValid(*aProfile);

        if (isValid)
        {
            myRunner.Load(*aProfile);
            myState = State::ProfileReady;
        }

        return isValid ? Result::Accepted : Result::InvalidProfile;
    }

    Result ModeController::PrivStart()
    {
        // The limits may have changed since it was loaded
        const bool isValid = PrivIsProfileValid(myRunner.GetProfile());
        if (isValid)
        {
            myStateBeforeCheck = myState;
            myState = State::ProfileChecking;
        }
        return isValid ? Result::Accepted : Result::InvalidProfile;
    }

    Result ModeController::PrivJump(std::uint32_t someSeconds)
    {
        ProfileRunner::Position position;
        const bool isValid = myRunner.FindTime(std::chrono::seconds(someSeconds), position);

        if (isValid)
        {
            const bool isSameRun = (myState == State::ProfileRunning) || (myState == State::ProfilePaused);
            myRunner.Jump(position, isSameRun);
            if (myState == State::ProfileCompleted)
            {
                myState = State::ProfileReady;
            }
            if (myStateBeforeCheck == State::ProfileCompleted)
            {
                // Cancelling a pause must not claim that the run is complete
                myStateBeforeCheck = State::ProfileReady;
            }
        }

        return isValid ? Result::Accepted : Result::InvalidPosition;
    }

    Result ModeController::PrivSetTemp(float aTarget)
    {
        const bool isValid = PrivIsTargetValid(aTarget);

        if (isValid)
        {
            myManualTarget = aTarget;
            if (myState == State::ManualIdle)
            {
                myIsHoldPaused = false;
                myState = State::ManualChecking;
            }
        }

        return isValid ? Result::Accepted : Result::TargetOutOfRange;
    }

    void ModeController::PrivSelectProfile()
    {
        if (PrivIsProfileState(myState))
        {
            // Already in Profile mode, so a stray click can't interrupt a run
        }
        else if (myRunner.IsInProgress())
        {
            myState = State::ProfileStopped;
        }
        else if (myRunner.IsLoaded())
        {
            myRunner.Rewind();
            myState = State::ProfileReady;
        }
        else
        {
            myState = State::ProfileEmpty;
        }
    }

    bool ModeController::PrivIsTargetValid(float aTarget) const
    {
        // Also false for NaN
        return (aTarget >= myConfig.minTargetTemp) && (aTarget <= myConfig.maxTargetTemp);
    }

    bool ModeController::PrivIsProfileValid(const Furnace::Profile& aProfile) const
    {
        // The furnace can already be colder than the lowest target
        bool isValid = (!aProfile.segments.empty()) && (aProfile.startTemp >= myConfig.minKilnTemp) &&
                       (aProfile.startTemp <= myConfig.maxTargetTemp);

        for (const Furnace::ProfileSegment& segment : aProfile.segments)
        {
            isValid = isValid && PrivIsTargetValid(segment.target) &&
                      (segment.rampTime.count() >= 0) && (segment.dwellTime.count() >= 0);
        }

        return isValid;
    }

    bool ModeController::PrivIsProfileState(State aState)
    {
        return (aState >= State::ProfileEmpty) && (aState <= State::ProfileCompleted);
    }

    bool ModeController::PrivIsManualState(State aState)
    {
        return (aState >= State::ManualIdle) && (aState <= State::ManualPaused);
    }
}
