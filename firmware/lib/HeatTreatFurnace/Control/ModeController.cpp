#include "Control/ModeController.hpp"

namespace HeatTreatFurnace::Control
{
    ModeController::ModeController(const ControlConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    CommandSet ModeController::GetAllowed(State aState)
    {
        constexpr CommandSet LOAD = ToBit(CommandId::Load);
        constexpr CommandSet CLEAR = ToBit(CommandId::Clear);
        constexpr CommandSet START = ToBit(CommandId::Start);
        constexpr CommandSet SET_TEMP = ToBit(CommandId::SetTemp);
        constexpr CommandSet STOP_OFF = ToBit(CommandId::Stop) | ToBit(CommandId::Off);
        constexpr CommandSet ALWAYS = STOP_OFF | ToBit(CommandId::SelectProfile) | ToBit(CommandId::SelectManual);

        CommandSet allowed = 0U;

        switch (aState)
        {
        case State::Off:
        case State::ProfileEmpty:
            allowed = ALWAYS | LOAD;
            break;
        case State::ProfileReady:
        case State::ProfileStopped:
        case State::ProfileCompleted:
            allowed = ALWAYS | LOAD | CLEAR | START;
            break;
        case State::ProfileChecking:
            allowed = ALWAYS;
            break;
        case State::ProfileRunning:
            allowed = ALWAYS | ToBit(CommandId::CalibrateCurrent);
            break;
        case State::ManualIdle:
            allowed = ALWAYS | LOAD | SET_TEMP;
            break;
        case State::ManualChecking:
            allowed = ALWAYS | SET_TEMP;
            break;
        case State::ManualHolding:
            allowed = ALWAYS | SET_TEMP | ToBit(CommandId::CalibrateCurrent);
            break;
        case State::Fault:
            allowed = STOP_OFF | ToBit(CommandId::ClearFault);
            break;
        default:
            break;
        }

        return allowed;
    }

    Result ModeController::Apply(const Command& aCommand, const Furnace::Profile* aProfile, bool anIsK2Closed)
    {
        const bool isAllowed = (GetAllowed(myState) & ToBit(aCommand.id)) != 0U;
        const bool startsHeating = (aCommand.id == CommandId::Start) ||
                                   ((aCommand.id == CommandId::SetTemp) && (myState == State::ManualIdle));
        Result result = Result::Accepted;

        if (!isAllowed)
        {
            result = (myState == State::Fault) ? Result::FaultActive : Result::NotAllowedNow;
        }
        else if (startsHeating && (!anIsK2Closed))
        {
            result = Result::SwitchedOffAtFurnace;
        }
        else
        {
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
                result = PrivStart(aCommand);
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
            default:
                result = Result::NotAllowedNow;
                break;
            }
        }

        return result;
    }

    void ModeController::OnCheckPassed(float aKilnTemp)
    {
        if (myState == State::ManualChecking)
        {
            myState = State::ManualHolding;
        }
        else if (myState == State::ProfileChecking)
        {
            if (myStartPosition.has_value())
            {
                myRunner.Begin(*myStartPosition, aKilnTemp);
            }
            else if (!myRunner.IsInProgress())
            {
                const ProfileRunner::Position startOfProgram;
                myRunner.Begin(startOfProgram, aKilnTemp);
            }
            else
            {
                // Resuming: the runner still has its place
            }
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
            myState = myStateBeforeCheck;
            break;
        case State::ProfileRunning:
            myState = State::ProfileStopped;
            break;
        case State::ManualChecking:
        case State::ManualHolding:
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

    std::optional<float> ModeController::Update(Millis anElapsed)
    {
        std::optional<float> target;

        if (myState == State::ManualHolding)
        {
            target = myManualTarget;
        }
        else if (myState == State::ProfileRunning)
        {
            const float profileTarget = myRunner.Advance(anElapsed);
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

        return target;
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

    Result ModeController::PrivLoad(const Furnace::Profile* aProfile)
    {
        bool isValid = (aProfile != nullptr) && (!aProfile->segments.empty());

        if (isValid)
        {
            for (const Furnace::ProfileSegment& segment : aProfile->segments)
            {
                isValid = isValid && PrivIsTargetValid(segment.target) &&
                          (segment.rampTime.count() >= 0) && (segment.dwellTime.count() >= 0);
            }
        }

        if (isValid)
        {
            myRunner.Load(*aProfile);
            myState = State::ProfileReady;
        }

        return isValid ? Result::Accepted : Result::InvalidProgram;
    }

    Result ModeController::PrivStart(const Command& aCommand)
    {
        ProfileRunner::Position position;
        const bool hasPosition = (aCommand.segment > 0U) || (aCommand.minute > 0U);
        bool isValid = true;

        if (aCommand.segment > 0U)
        {
            isValid = myRunner.FindSegment(aCommand.segment, position);
        }
        else if (aCommand.minute > 0U)
        {
            isValid = myRunner.FindMinute(aCommand.minute, position);
        }
        else
        {
            // Start from the beginning, or resume
        }

        if (isValid)
        {
            // Applied only once the self-test passes, so cancelling it leaves the old place alone
            myStartPosition.reset();
            if (hasPosition)
            {
                myStartPosition = position;
            }
            myStateBeforeCheck = myState;
            myState = State::ProfileChecking;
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

    bool ModeController::PrivIsProfileState(State aState)
    {
        return (aState >= State::ProfileEmpty) && (aState <= State::ProfileCompleted);
    }

    bool ModeController::PrivIsManualState(State aState)
    {
        return (aState >= State::ManualIdle) && (aState <= State::ManualHolding);
    }
}
