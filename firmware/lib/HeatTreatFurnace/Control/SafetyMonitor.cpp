#include "Control/SafetyMonitor.hpp"

namespace HeatTreatFurnace::Control
{
    SafetyMonitor::SafetyMonitor(const ControlConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    void SafetyMonitor::Update(const Readings& aReadings)
    {
        Trip(PrivFindFault(aReadings));
    }

    void SafetyMonitor::Trip(FaultCode aCode)
    {
        if (myFault == FaultCode::None)
        {
            myFault = aCode;
        }
    }

    bool SafetyMonitor::TryClear(const Readings& aReadings)
    {
        const bool canClear = PrivFindFault(aReadings) == FaultCode::None;

        if (canClear)
        {
            myFault = FaultCode::None;
        }

        return canClear;
    }

    bool SafetyMonitor::HasFault() const
    {
        return myFault != FaultCode::None;
    }

    FaultCode SafetyMonitor::GetFault() const
    {
        return myFault;
    }

    FaultCode SafetyMonitor::PrivFindFault(const Readings& aReadings) const
    {
        FaultCode fault = FaultCode::None;

        // The comparisons are written so that a NaN reading is a fault
        if (!aReadings.isKilnValid)
        {
            fault = FaultCode::KilnThermocouple;
        }
        else if (aReadings.kilnAge.count() > myConfig.maxReadingAge.count())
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
        else if (!aReadings.isCaseValid)
        {
            fault = FaultCode::CaseThermocouple;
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
}
