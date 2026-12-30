#include "Control/SafetyMonitor.hpp"

namespace HeatTreatFurnace::Control
{
    SafetyMonitor::SafetyMonitor(const ControlConfig& aConfig)
        : myConfig(aConfig),
          myKilnErrors(aConfig.kilnSensor.faultLimit, aConfig.kilnSensor.faultWindow),
          myCaseErrors(aConfig.caseSensor.faultLimit, aConfig.caseSensor.faultWindow)
    {
    }

    void SafetyMonitor::SetConfig(const ControlConfig& aConfig)
    {
        myConfig = aConfig;
        myKilnErrors = FaultCounter(aConfig.kilnSensor.faultLimit, aConfig.kilnSensor.faultWindow);
        myCaseErrors = FaultCounter(aConfig.caseSensor.faultLimit, aConfig.caseSensor.faultWindow);
    }

    void SafetyMonitor::Update(const Readings& aReadings, const PowerRequest& anOutputs, const CurrentLimits& aLimits, Millis anElapsed)
    {
        const bool isK2Released = !IsPowerAllowed();
        myHasK2Opened = myHasK2Opened || (!aReadings.isK2Closed);

        myK1WrongTime = (aReadings.isK1Closed != anOutputs.closeK1) ? (myK1WrongTime + anElapsed) : Millis{0};
        myK1OpenTime = anOutputs.closeK1 ? Millis{0} : (myK1OpenTime + anElapsed);
        myK2ReleasedTime = (isK2Released && aReadings.isK2Closed) ? (myK2ReleasedTime + anElapsed) : Millis{0};

        const bool isKilnFailing = myKilnErrors.Update(!aReadings.isKilnValid, anElapsed);
        const bool isCaseFailing = myCaseErrors.Update(!aReadings.isCaseValid, anElapsed);
        Trip(isKilnFailing ? FaultCode::KilnThermocouple : FaultCode::None);
        Trip(isCaseFailing ? FaultCode::CaseThermocouple : FaultCode::None);
        Trip(PrivFindTemperatureFault(aReadings));
        Trip(PrivFindPowerFault(aReadings, anOutputs, aLimits));
        Trip(PrivFindStuckButton(aReadings));
    }

    void SafetyMonitor::Trip(FaultCode aCode)
    {
        if (myFault == FaultCode::None)
        {
            myFault = aCode;
        }
        else if ((aCode != FaultCode::None) && (aCode != myFault))
        {
            myFollowingFault = aCode;
        }
        else
        {
            // No fault, or the same one again
        }
    }

    FaultCode SafetyMonitor::TryClear(const Readings& aReadings)
    {
        const FaultCode cause = PrivFindCause(aReadings);

        if (cause == FaultCode::None)
        {
            myFault = FaultCode::None;
            myFollowingFault = FaultCode::None;
            myKilnErrors.Reset();
            myCaseErrors.Reset();
        }

        return cause;
    }

    bool SafetyMonitor::HasFault() const
    {
        return myFault != FaultCode::None;
    }

    bool SafetyMonitor::IsPowerAllowed() const
    {
        return myHasK2Opened && (!HasFault());
    }

    FaultCode SafetyMonitor::GetFollowingFault() const
    {
        return myFollowingFault;
    }

    FaultCode SafetyMonitor::GetFault() const
    {
        return myFault;
    }

    FaultCode SafetyMonitor::PrivFindCause(const Readings& aReadings) const
    {
        const FaultCode temperatureFault = PrivFindTemperatureFault(aReadings);
        FaultCode cause = temperatureFault;

        if (!aReadings.isKilnValid)
        {
            cause = FaultCode::KilnThermocouple;
        }
        else if (!aReadings.isCaseValid)
        {
            cause = FaultCode::CaseThermocouple;
        }
        else if (temperatureFault == FaultCode::None)
        {
            const FaultCode powerFault = PrivFindPowerLeftOn(aReadings);
            cause = (powerFault == FaultCode::None) ? PrivFindStuckButton(aReadings) : powerFault;
        }
        else
        {
            // A temperature is outside its limits
        }

        return cause;
    }

    FaultCode SafetyMonitor::PrivFindPowerLeftOn(const Readings& aReadings) const
    {
        FaultCode cause = FaultCode::None;

        if (!aReadings.isCurrentValid)
        {
            cause = FaultCode::CurrentSensor;
        }
        else if (!(aReadings.current < myConfig.minOnCurrent))
        {
            cause = FaultCode::SsrStuckOn;
        }
        else if (aReadings.isK1Closed)
        {
            cause = FaultCode::K1DidNotOpen;
        }
        else if (aReadings.isK2Closed)
        {
            cause = FaultCode::K2DidNotOpen;
        }
        else
        {
            // Everything is off
        }

        return cause;
    }

    FaultCode SafetyMonitor::PrivFindStuckButton(const Readings& aReadings)
    {
        FaultCode fault = FaultCode::None;

        switch (aReadings.stuckButton)
        {
        case StuckButton::Start:
            fault = FaultCode::StartButtonStuck;
            break;
        case StuckButton::Stop:
            fault = FaultCode::StopButtonStuck;
            break;
        case StuckButton::Knob:
            fault = FaultCode::KnobStuck;
            break;
        case StuckButton::None:
        default:
            break;
        }

        return fault;
    }

    FaultCode SafetyMonitor::PrivFindTemperatureFault(const Readings& aReadings) const
    {
        FaultCode fault = FaultCode::None;

        // Stale means that nothing tried to read it, or it never answered. The comparisons are written so that a NaN
        // reading is a fault
        if (aReadings.kilnAge.count() > myConfig.maxReadingAge.count())
        {
            fault = aReadings.isKilnValid ? FaultCode::KilnReadingStale : FaultCode::KilnThermocouple;
        }
        else if (!(aReadings.kilnTemp <= myConfig.maxKilnTemp))
        {
            fault = FaultCode::KilnTooHot;
        }
        else if (aReadings.kilnTemp < myConfig.minKilnTemp)
        {
            fault = FaultCode::KilnTooCold;
        }
        else if (aReadings.caseAge.count() > myConfig.maxReadingAge.count())
        {
            fault = aReadings.isCaseValid ? FaultCode::CaseReadingStale : FaultCode::CaseThermocouple;
        }
        else if (!(aReadings.caseTemp <= myConfig.maxCaseTemp))
        {
            fault = FaultCode::CaseTooHot;
        }
        else
        {
            // All readings are within limits
        }

        return fault;
    }

    FaultCode SafetyMonitor::PrivFindPowerFault(const Readings& aReadings, const PowerRequest& anOutputs, const CurrentLimits& aLimits) const
    {
        const Millis currentStopTime = myConfig.contactorSettleTime + myConfig.ssrSwitchTime + CURRENT_MEASURING_TIME;
        FaultCode fault = FaultCode::None;

        if (!aReadings.isCurrentValid)
        {
            fault = FaultCode::CurrentSensor;
        }
        else if (!(aReadings.peakCurrent <= aLimits.maxOn))
        {
            // The peak, because a short pulse can start and end between two readings
            fault = FaultCode::CurrentTooHigh;
        }
        else if ((myK1OpenTime.count() > currentStopTime.count()) && (aReadings.current >= myConfig.minOnCurrent))
        {
            // The sensor's zero may not be known yet, so this looks for real element current
            fault = FaultCode::K1NotBlocking;
        }
        else if (myK2ReleasedTime.count() > myConfig.contactorSettleTime.count())
        {
            fault = FaultCode::K2DidNotOpen;
        }
        else if (myK1WrongTime.count() > myConfig.contactorSettleTime.count())
        {
            fault = anOutputs.closeK1 ? FaultCode::K1DidNotClose : FaultCode::K1DidNotOpen;
        }
        else
        {
            // Everything is doing what it was told
        }

        return fault;
    }
}
