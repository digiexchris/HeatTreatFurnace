#include "Control/SafetyMonitor.hpp"

namespace HeatTreatFurnace::Control
{
    SafetyMonitor::SafetyMonitor(const ControlConfig& aConfig)
        : myConfig(aConfig),
          myKilnErrors(aConfig.sensorFaultLimit, aConfig.sensorFaultWindow),
          myCaseErrors(aConfig.sensorFaultLimit, aConfig.sensorFaultWindow)
    {
    }

    void SafetyMonitor::SetConfig(const ControlConfig& aConfig)
    {
        myConfig = aConfig;
        myKilnErrors = FaultCounter(aConfig.sensorFaultLimit, aConfig.sensorFaultWindow);
        myCaseErrors = FaultCounter(aConfig.sensorFaultLimit, aConfig.sensorFaultWindow);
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

    bool SafetyMonitor::TryClear(const Readings& aReadings)
    {
        const bool isPowerOff = (!aReadings.isK1Closed) && (!aReadings.isK2Closed) && (aReadings.current < myConfig.minOnCurrent);
        const bool canClear = aReadings.isKilnValid && aReadings.isCaseValid && isPowerOff &&
                              (PrivFindTemperatureFault(aReadings) == FaultCode::None);

        if (canClear)
        {
            myFault = FaultCode::None;
            myFollowingFault = FaultCode::None;
            myKilnErrors.Reset();
            myCaseErrors.Reset();
        }

        return canClear;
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

    FaultCode SafetyMonitor::PrivFindTemperatureFault(const Readings& aReadings) const
    {
        FaultCode fault = FaultCode::None;

        // The comparisons are written so that a NaN reading is a fault
        if (aReadings.kilnAge.count() > myConfig.maxReadingAge.count())
        {
            fault = FaultCode::KilnReadingStale;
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
            fault = FaultCode::CaseReadingStale;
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

        // The peak, because a short pulse can start and end between two readings
        if (!(aReadings.peakCurrent <= aLimits.maxOn))
        {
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
