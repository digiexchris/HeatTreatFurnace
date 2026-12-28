#include "Communication/Messages.hpp"

#include <etl/to_string.h>

namespace HeatTreatFurnace::Communication
{
    namespace
    {
        [[nodiscard]] bool IsHeating(Control::State aState)
        {
            return (aState == Control::State::ProfileChecking) || (aState == Control::State::ProfileRunning) ||
                   (aState == Control::State::ManualChecking) || (aState == Control::State::ManualHolding);
        }

        [[nodiscard]] const char* ExplainNotAllowed(Control::State aState, Control::CommandId aCommand)
        {
            const bool isPaused = (aState == Control::State::ProfilePaused) || (aState == Control::State::ManualPaused);
            const bool isManual = (aState == Control::State::ManualIdle) || (aState == Control::State::ManualHolding);
            const char* text = "That can't be done now.";

            if (aCommand == Control::CommandId::CalibrateCurrent)
            {
                text = "Start heating first, so there is current to measure.";
            }
            else if (aCommand == Control::CommandId::LearnCurrent)
            {
                text = "Calibrate the current sensor first.";
            }
            else if ((aCommand == Control::CommandId::SetTemp) && (!isManual))
            {
                text = "Choose Manual first.";
            }
            else if (IsHeating(aState))
            {
                text = "The furnace is heating. Press Stop first.";
            }
            else if (isPaused)
            {
                text = "The furnace is paused because the lid is open. Press Stop first.";
            }
            else if (aState == Control::State::ProfileEmpty)
            {
                text = "Load a profile first.";
            }
            else if ((aState == Control::State::Off) || (aState == Control::State::ManualIdle))
            {
                text = "Load a profile, or choose Profile first.";
            }
            else
            {
                // Nothing more is known
            }

            return text;
        }

        void AppendTemp(etl::istring& aText, float aTemp)
        {
            etl::format_spec format;
            (void)format.precision(0U);
            (void)etl::to_string(aTemp, aText, format, true);
            (void)aText.append("°C");
        }
    }

    void AppendFault(etl::istring& aText, Control::FaultCode aCode, const Control::Readings& aReadings, Text::Equipment anEquipment)
    {
        Control::SensorError error = Control::SensorError::None;
        if (aCode == Control::FaultCode::KilnThermocouple)
        {
            error = aReadings.kilnError;
        }
        if (aCode == Control::FaultCode::CaseThermocouple)
        {
            error = aReadings.caseError;
        }

        (void)aText.append("Error ");
        (void)etl::to_string(static_cast<uint16_t>(aCode), aText, true);
        (void)aText.append(": ");
        Text::AppendFor(aText, Control::ToText(aCode), anEquipment);
        if (error != Control::SensorError::None)
        {
            (void)aText.append(": ");
            (void)aText.append(Control::ToText(error));
        }
    }

    void AppendRefusal(etl::istring& aText, const Control::Reply& aReply, Control::CommandId aCommand, const RefusalContext& aContext)
    {
        const char* text = "";

        switch (aReply.result)
        {
        case Control::Result::NotAllowedNow:
            text = ExplainNotAllowed(aContext.snapshot.state, aCommand);
            break;
        case Control::Result::FaultActive:
            text = "Fix the fault, then press Clear Fault.";
            break;
        case Control::Result::FaultCausePresent:
            AppendFault(aText, aReply.cause, aContext.snapshot.readings, aContext.equipment);
            text = ". Press Clear Fault once it's fixed.";
            break;
        case Control::Result::SwitchedOffAtFurnace:
            text = "Press ON at the furnace first.";
            break;
        case Control::Result::LidOpen:
            text = "The lid is open. Close it first.";
            break;
        case Control::Result::InvalidProfile:
            text = "This profile has no steps, or a target outside your limits. Check it in the editor.";
            break;
        case Control::Result::InvalidPosition:
            text = "That is past the end of the profile.";
            break;
        case Control::Result::TargetOutOfRange:
            (void)aText.append("Enter a temperature between ");
            AppendTemp(aText, aContext.minTarget);
            (void)aText.append(" and ");
            AppendTemp(aText, aContext.maxTarget);
            text = ".";
            break;
        case Control::Result::CalibrationNotReady:
            text = "Not enough heating measured yet. Try again in a few seconds.";
            break;
        case Control::Result::CalibrationImplausible:
            text = "Too far from the sensor's reading. Check the meter and the sensor.";
            break;
        case Control::Result::Accepted:
        default:
            // Nothing to explain
            break;
        }

        Text::AppendFor(aText, text, aContext.equipment);
    }
}
