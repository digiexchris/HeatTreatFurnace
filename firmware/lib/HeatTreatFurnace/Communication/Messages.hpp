#ifndef HEATTREATFURNACE_COMMUNICATION_MESSAGES_HPP
#define HEATTREATFURNACE_COMMUNICATION_MESSAGES_HPP

#include "Control/Mailbox.hpp"
#include "Text/Equipment.hpp"

#include <etl/string.h>

namespace HeatTreatFurnace::Communication
{
    /// Add a fault as the user sees it, such as "Error 202: Case thermocouple fault: open circuit"
    void AppendFault(etl::istring& aText, Control::FaultCode aCode, const Control::Readings& aReadings, Text::Equipment anEquipment);

    /// What the reasons for refusing a command depend on
    struct RefusalContext
    {
        const Control::Snapshot& snapshot;
        float minTarget; ///< In degrees C
        float maxTarget;
        Text::Equipment equipment;
    };

    /// Add why a command was refused and what to do about it. Temperatures are in degrees C, which the web page may convert
    void AppendRefusal(etl::istring& aText, const Control::Reply& aReply, Control::CommandId aCommand, const RefusalContext& aContext);
}

#endif // HEATTREATFURNACE_COMMUNICATION_MESSAGES_HPP
