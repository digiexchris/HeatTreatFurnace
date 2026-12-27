#include "Storage/SafetyRecorder.hpp"

#include <cmath>

namespace HeatTreatFurnace::Storage
{
    SafetyRecorder::SafetyRecorder(ISafetyStorage& aStorage, Log::LogService& aLogger)
        : myStorage(aStorage),
          myLogger(aLogger)
    {
    }

    Control::SavedSafety SafetyRecorder::Load()
    {
        Control::SavedSafety saved;
        const LoadResult result = myStorage.Load(saved);

        if (result == LoadResult::Loaded)
        {
            mySaved = saved;
        }
        else if (result == LoadResult::Damaged)
        {
            // Not kept in mySaved, so the next update replaces the damaged data
            saved = mySaved;
            saved.fault.code = Control::FaultCode::SavedDataDamaged;
        }
        else
        {
            saved = mySaved;
        }

        return saved;
    }

    void SafetyRecorder::Update(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs)
    {
        if (aSnapshot.isValid)
        {
            PrivLog(aSnapshot);

            const bool isFaultChanged = aSnapshot.fault != mySaved.fault.code;
            if (isFaultChanged || PrivIsCalibrationChanged(aSnapshot.calibration))
            {
                const Control::FaultRecord noFault;
                Control::SavedSafety next = mySaved;
                next.calibration = aSnapshot.calibration;
                if (isFaultChanged)
                {
                    next.fault = (aSnapshot.fault == Control::FaultCode::None) ? noFault : aSnapshot.faultRecord;
                    next.fault.code = aSnapshot.fault;
                    next.fault.timeMs = aTimeMs;
                }

                const bool isSaved = myStorage.Save(next);
                if (isSaved)
                {
                    mySaved = next;
                }
                else if (!myHasSaveFailed)
                {
                    myLogger.Log(Log::LogLevel::Error, "Safety", "Can't save the fault and calibration; still trying");
                }
                else
                {
                    // Already logged
                }
                myHasSaveFailed = !isSaved;
            }
        }
    }

    void SafetyRecorder::PrivLog(const Control::Snapshot& aSnapshot)
    {
        if (aSnapshot.fault != myLoggedFault)
        {
            if (aSnapshot.fault == Control::FaultCode::None)
            {
                myLogger.Log(Log::LogLevel::Info, "Safety", "Fault cleared");
            }
            else
            {
                const Control::FaultRecord& record = aSnapshot.faultRecord;
                myLogger.Log(Log::LogLevel::Error, "Safety", "Fault {} {}: {}, kiln {:.1f} C, case {:.1f} C, target {:.1f} C, {:.1f} A",
                             static_cast<std::uint16_t>(aSnapshot.fault), Control::ToText(aSnapshot.fault), Control::ToText(record.state),
                             record.readings.kilnTemp, record.readings.caseTemp, record.targetTemp, record.readings.current);
            }
            myLoggedFault = aSnapshot.fault;
        }

        if (aSnapshot.followingFault != myLoggedFollowingFault)
        {
            if (aSnapshot.followingFault != Control::FaultCode::None)
            {
                myLogger.Log(Log::LogLevel::Error, "Safety", "Followed by fault {} {}",
                             static_cast<std::uint16_t>(aSnapshot.followingFault), Control::ToText(aSnapshot.followingFault));
            }
            myLoggedFollowingFault = aSnapshot.followingFault;
        }

        if (aSnapshot.failedSsrChecks != myLoggedFailures)
        {
            myLogger.Log(Log::LogLevel::Warn, "Safety", "SSR check failed: {:.1f} A ({} failed since startup)",
                         aSnapshot.readings.current, aSnapshot.failedSsrChecks);
            myLoggedFailures = aSnapshot.failedSsrChecks;
        }
    }

    bool SafetyRecorder::PrivIsCalibrationChanged(const Control::Calibration& aCalibration) const
    {
        // The zero is measured at every start, so save it only with a new calibration
        const Control::Calibration& saved = mySaved.calibration;
        constexpr float TOLERANCE = 0.0001F;
        return (aCalibration.isCalibrated != saved.isCalibrated) ||
               (std::fabs(aCalibration.factor - saved.factor) > TOLERANCE) ||
               (std::fabs(aCalibration.normalCurrent - saved.normalCurrent) > TOLERANCE);
    }
}
