#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    const char* ToText(State aState)
    {
        switch (aState)
        {
        case State::Off:
            return "Off";
        case State::ProfileEmpty:
            return "Profile, none loaded";
        case State::ProfileReady:
            return "Profile ready";
        case State::ProfileChecking:
        case State::ManualChecking:
            return "power self-test";
        case State::ProfileRunning:
            return "Profile running";
        case State::ProfilePaused:
            return "Profile paused";
        case State::ProfileStopped:
            return "Profile stopped";
        case State::ProfileCompleted:
            return "Profile completed";
        case State::ManualIdle:
            return "Manual idle";
        case State::ManualHolding:
            return "Manual holding";
        case State::ManualPaused:
            return "Manual paused";
        case State::Fault:
            return "Fault";
        default:
            return "Unknown";
        }
    }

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
        case Result::LidOpen:
            return "The lid is open. Close it first";
        case Result::InvalidProfile:
            return "The profile is empty or has a target outside the limits";
        case Result::InvalidPosition:
            return "That is past the end of the profile";
        case Result::TargetOutOfRange:
            return "The temperature is outside the limits";
        case Result::CalibrationNotReady:
            return "Not enough heating measured yet; try again in a few seconds";
        case Result::CalibrationImplausible:
            return "Too far from the sensor's reading; check the meter and the sensor";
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
        case FaultCode::SavedDataDamaged:
            return "Saved safety data unreadable: an earlier fault may have been lost";
        default:
            return "Unknown";
        }
    }
}
