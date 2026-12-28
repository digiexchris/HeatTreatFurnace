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

    const char* ToText(FaultCode aCode)
    {
        switch (aCode)
        {
        case FaultCode::None:
            return "No fault";
        case FaultCode::KilnTooHot:
            return "Furnace over maximum temperature";
        case FaultCode::KilnTooCold:
            return "Furnace under minimum temperature";
        case FaultCode::CaseTooHot:
            return "Case over maximum temperature";
        case FaultCode::KilnNotHeating:
            return "Furnace not heating: no temperature rise";
        case FaultCode::KilnThermocouple:
            return "Furnace thermocouple fault";
        case FaultCode::CaseThermocouple:
            return "Case thermocouple fault";
        case FaultCode::KilnReadingStale:
            return "Furnace temperature reading stale";
        case FaultCode::CaseReadingStale:
            return "Case temperature reading stale";
        case FaultCode::SsrStuckOn:
            return "SSR stuck on: current while commanded off";
        case FaultCode::NoHeatingCurrent:
            return "No or low current while commanded on: failed element, open circuit, SSR stuck off, or current sensor";
        case FaultCode::CurrentTooHigh:
            return "Current too high";
        case FaultCode::K1NotBlocking:
            return "Heater contactor (K1) not blocking current";
        case FaultCode::CurrentSensorZero:
            return "Current sensor zero out of range";
        case FaultCode::K1DidNotClose:
            return "Heater contactor (K1) did not close";
        case FaultCode::K1DidNotOpen:
            return "Heater contactor (K1) did not open";
        case FaultCode::K2DidNotOpen:
            return "Main contactor (K2) did not open when tripped";
        case FaultCode::SavedDataDamaged:
            return "Saved safety data unreadable: an earlier fault may have been lost";
        case FaultCode::StartButtonStuck:
            return "START button stuck on the front panel";
        case FaultCode::StopButtonStuck:
            return "STOP button stuck on the front panel";
        case FaultCode::KnobStuck:
            return "Knob stuck pressed on the front panel";
        default:
            return "Unknown";
        }
    }

    const char* ToText(SensorError anError)
    {
        switch (anError)
        {
        case SensorError::OpenCircuit:
            return "open circuit";
        case SensorError::ShortToGround:
            return "shorted to ground";
        case SensorError::ShortToSupply:
            return "shorted to the supply";
        case SensorError::None:
        default:
            return "";
        }
    }
}
