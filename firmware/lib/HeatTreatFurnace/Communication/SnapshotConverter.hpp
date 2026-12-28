#ifndef HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP
#define HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP

#include "Communication/IStateProvider.hpp"
#include "Control/Mailbox.hpp"
#include "Storage/LastRunStore.hpp"
#include "Text/Equipment.hpp"

namespace HeatTreatFurnace::Communication
{
    /// Something may still be heating, although K2 should have cut the power
    [[nodiscard]] bool IsPowerStuck(Control::FaultCode aCode);

    /**
     * @brief Fill in everything the control snapshot knows
     * @param aSnapshot The control task's latest snapshot
     * @param aTimeMs Current time, used to work out when the profile started and should end
     * @param anEquipment What messages call it
     * @param aState Set except for the environment temperature, rate of change, energy, last run, and simulator fields
     */
    void FillState(const Control::Snapshot& aSnapshot, int64_t aTimeMs, Text::Equipment anEquipment, FurnaceStateData& aState);

    /// Pass 0 if the line voltage isn't known, which leaves out the energy
    [[nodiscard]] ::Furnace::TimeSource ToMessage(Storage::TimeSource aSource);

    [[nodiscard]] LastRunData Describe(const Storage::LastRun& aRun, float aVoltage);
}

#endif // HEATTREATFURNACE_COMMUNICATION_SNAPSHOT_CONVERTER_HPP
