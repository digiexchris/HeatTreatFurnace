#ifndef HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP
#define HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP

#include "Communication/IStateProvider.hpp"
#include "Control/Mailbox.hpp"
#include "Storage/LastRunStore.hpp"

namespace HeatTreatFurnace::Communication
{
    /**
     * @brief Fill in everything the control snapshot knows
     * @param aSnapshot The control task's latest snapshot
     * @param aTimeMs Current time, used to work out when the profile started and should end
     * @param aState Set except for the environment temperature, rate of change, energy, last run, and simulator fields
     */
    void FillState(const Control::Snapshot& aSnapshot, int64_t aTimeMs, FurnaceStateData& aState);

    /// Pass 0 if the line voltage isn't known, which leaves out the energy
    [[nodiscard]] LastRunData Describe(const Storage::LastRun& aRun, float aVoltage);
}

#endif // HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP
