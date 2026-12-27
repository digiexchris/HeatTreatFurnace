#ifndef HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP
#define HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP

#include "Communication/IStateProvider.hpp"
#include "Control/Mailbox.hpp"

namespace HeatTreatFurnace::Communication
{
    /**
     * @brief Fill in everything the control snapshot knows
     * @param aSnapshot The control task's latest snapshot
     * @param aTimeMs Current time, used to work out when the profile started and should end
     * @param aState Set except for the environment temperature, rate of change, and simulator fields
     */
    void FillState(const Control::Snapshot& aSnapshot, int64_t aTimeMs, FurnaceStateData& aState);
}

#endif // HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP
