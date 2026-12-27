#ifndef HEATTREATFURNACE_STORAGE_SAFETY_RECORDER_HPP
#define HEATTREATFURNACE_STORAGE_SAFETY_RECORDER_HPP

#include "Control/Mailbox.hpp"
#include "Log/LogService.hpp"
#include "Storage/ISafetyStorage.hpp"

namespace HeatTreatFurnace::Storage
{
    /**
     * @brief Saves and logs faults and calibration as they appear in the control snapshot
     *
     * Runs outside the control task, so a slow write never delays control. A fault's outputs are already off by the time
     * its snapshot is published.
     */
    class SafetyRecorder
    {
    public:
        SafetyRecorder(ISafetyStorage& aStorage, Log::LogService& aLogger);

        /// Read what was saved, for ControlLoop::Restore. Damaged data counts as a fault, since it may have hidden one
        [[nodiscard]] Control::SavedSafety Load();

        /// Call regularly. Writes only when something has changed, and tries again if a write fails
        void Update(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs);

    private:
        void PrivLog(const Control::Snapshot& aSnapshot);
        [[nodiscard]] bool PrivIsCalibrationChanged(const Control::Calibration& aCalibration) const;

        ISafetyStorage& myStorage;
        Log::LogService& myLogger;
        Control::SavedSafety mySaved;
        Control::FaultCode myLoggedFault = Control::FaultCode::None;
        Control::FaultCode myLoggedFollowingFault = Control::FaultCode::None;
        std::uint32_t myLoggedFailures = 0U;
        bool myHasSaveFailed = false;
    };
}

#endif // HEATTREATFURNACE_STORAGE_SAFETY_RECORDER_HPP
