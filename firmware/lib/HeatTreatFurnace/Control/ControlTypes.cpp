#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    const char* ToText(Result aResult)
    {
        switch (aResult)
        {
        case Result::Accepted:
            return "Accepted";
        case Result::NotAllowedNow:
            return "Not available in the current state";
        case Result::FaultActive:
            return "A fault is active; clear it first";
        case Result::FaultCausePresent:
            return "The cause of the fault is still present";
        case Result::SwitchedOffAtFurnace:
            return "Press ON at the furnace";
        case Result::InvalidProgram:
            return "The program is empty or has a target outside the limits";
        case Result::InvalidPosition:
            return "The program has no such segment or minute";
        case Result::TargetOutOfRange:
            return "The temperature is outside the limits";
        default:
            return "Unknown";
        }
    }

    const char* ToText(FaultCode aCode)
    {
        switch (aCode)
        {
        case FaultCode::None:
            return "No fault";
        case FaultCode::KilnTooHot:
            return "Kiln over maximum temperature";
        case FaultCode::KilnTooCold:
            return "Kiln under minimum temperature";
        case FaultCode::CaseTooHot:
            return "Case over maximum temperature";
        case FaultCode::KilnNotHeating:
            return "Kiln not heating: no temperature rise";
        case FaultCode::KilnThermocouple:
            return "Kiln thermocouple fault";
        case FaultCode::CaseThermocouple:
            return "Case thermocouple fault";
        case FaultCode::KilnReadingStale:
            return "Kiln temperature reading stale";
        case FaultCode::CaseReadingStale:
            return "Case temperature reading stale";
        case FaultCode::SsrStuckOn:
            return "SSR stuck on: current while commanded off";
        case FaultCode::NoHeatingCurrent:
            return "No or low current while commanded on: failed element, open circuit, SSR stuck off, or current sensor";
        case FaultCode::CurrentTooHigh:
            return "Current too high";
        case FaultCode::K1NotBlocking:
            return "K1 not blocking current";
        case FaultCode::CurrentSensorZero:
            return "Current sensor zero out of range";
        case FaultCode::K1DidNotClose:
            return "K1 did not close";
        case FaultCode::K1DidNotOpen:
            return "K1 did not open";
        case FaultCode::K2DidNotOpen:
            return "K2 did not open when tripped";
        default:
            return "Unknown";
        }
    }
}
