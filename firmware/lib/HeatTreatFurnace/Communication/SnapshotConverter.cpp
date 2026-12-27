#include "Communication/SnapshotConverter.hpp"

#include <etl/to_string.h>

namespace HeatTreatFurnace::Communication
{
    namespace
    {
        constexpr float HALF = 0.5F;

        uint32_t ToSeconds(Control::Millis aTime)
        {
            return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(aTime).count());
        }

        void FillMode(Control::State aControlState, FurnaceStateData& aState)
        {
            using Mode = ::Furnace::FurnaceMode;
            using Profile = ::Furnace::ProfileSubState;
            using Manual = ::Furnace::ManualSubState;

            const auto set = [&aState](Mode aMode, Profile aProfile, Manual aManual)
            {
                aState.mode = aMode;
                aState.profileState = aProfile;
                aState.manualState = aManual;
            };

            switch (aControlState)
            {
            case Control::State::ProfileEmpty:
                set(Mode::Profile, Profile::None, Manual::Off);
                break;
            case Control::State::ProfileReady:
                set(Mode::Profile, Profile::Loaded, Manual::Off);
                break;
            case Control::State::ProfileChecking:
                set(Mode::Profile, Profile::Checking, Manual::Off);
                break;
            case Control::State::ProfileRunning:
                set(Mode::Profile, Profile::Running, Manual::Off);
                break;
            case Control::State::ProfilePaused:
                set(Mode::Profile, Profile::Paused, Manual::Off);
                break;
            case Control::State::ProfileStopped:
                set(Mode::Profile, Profile::Stopped, Manual::Off);
                break;
            case Control::State::ProfileCompleted:
                set(Mode::Profile, Profile::Completed, Manual::Off);
                break;
            case Control::State::ManualIdle:
                set(Mode::Manual, Profile::None, Manual::Off);
                break;
            case Control::State::ManualChecking:
                set(Mode::Manual, Profile::None, Manual::Checking);
                break;
            case Control::State::ManualHolding:
                set(Mode::Manual, Profile::None, Manual::On);
                break;
            case Control::State::ManualPaused:
                set(Mode::Manual, Profile::None, Manual::Paused);
                break;
            case Control::State::Fault:
                set(Mode::Fault, Profile::None, Manual::Off);
                break;
            case Control::State::Off:
            default:
                set(Mode::Off, Profile::None, Manual::Off);
                break;
            }
        }
    }

    namespace
    {
        void AppendNumber(etl::istring& aText, float aValue, const char* aUnit)
        {
            etl::format_spec format;
            (void)format.precision(1U);
            (void)etl::to_string(aValue, aText, format, true);
            (void)aText.append(aUnit);
        }

        void AppendFault(etl::istring& aText, Control::FaultCode aCode)
        {
            (void)etl::to_string(static_cast<uint16_t>(aCode), aText, true);
            (void)aText.append(" ");
            (void)aText.append(Control::ToText(aCode));
        }

        /// For example "103 Case over maximum temperature (Manual holding, kiln 500.0 °C, case 71.0 °C, 29.5 A)"
        void FillError(const Control::Snapshot& aSnapshot, etl::istring& aText)
        {
            const Control::FaultRecord& record = aSnapshot.faultRecord;
            aText.clear();
            AppendFault(aText, aSnapshot.fault);
            (void)aText.append(" (");
            (void)aText.append(Control::ToText(record.state));
            if (record.selfTestStep > 0U)
            {
                (void)aText.append(" step ");
                (void)etl::to_string(record.selfTestStep, aText, true);
            }
            AppendNumber(aText.append(", kiln "), record.readings.kilnTemp, " °C, case ");
            AppendNumber(aText, record.readings.caseTemp, " °C, ");
            AppendNumber(aText, record.readings.current, " A)");

            if (aSnapshot.followingFault != Control::FaultCode::None)
            {
                (void)aText.append("; then ");
                AppendFault(aText, aSnapshot.followingFault);
            }
        }
    }

    void FillState(const Control::Snapshot& aSnapshot, int64_t aTimeMs, FurnaceStateData& aState)
    {
        FillMode(aSnapshot.state, aState);

        aState.kilnTemp = aSnapshot.readings.kilnTemp;
        aState.caseTemp = aSnapshot.readings.caseTemp;
        aState.boardTemp = aSnapshot.readings.boardTemp;
        aState.lastFaultCode = static_cast<uint16_t>(aSnapshot.faultRecord.code);
        aState.elementCurrent = aSnapshot.elementCurrent;
        aState.ssrReportNumber = aSnapshot.ssrReport.number;
        aState.ssrReportMs = static_cast<uint32_t>(std::chrono::duration_cast<Control::Millis>(aSnapshot.ssrReport.time).count());
        aState.ssrOnMs = static_cast<uint32_t>(std::chrono::duration_cast<Control::Millis>(aSnapshot.ssrReport.onTime).count());
        aState.ssrOnCurrent = aSnapshot.ssrReport.current;
        aState.isCurrentCalibrated = aSnapshot.calibration.isCalibrated;
        aState.isK1Closed = aSnapshot.readings.isK1Closed;
        aState.isK2Closed = aSnapshot.readings.isK2Closed;
        aState.selfTestStep = Control::PowerSelfTest::GetNumber(aSnapshot.selfTestStep);
        aState.setTemp = aSnapshot.hasTarget ? aSnapshot.targetTemp : 0.0F;
        aState.heatPercent = static_cast<uint8_t>(aSnapshot.power + HALF);
        aState.allowedCommands = aSnapshot.allowed;
        aState.isWaitingForTemperature = aSnapshot.isWaitingForTemperature;
        aState.profileName = aSnapshot.profileName;
        aState.currTimeMs = aTimeMs;
        aState.progStartMs = 0;
        aState.progEndMs = 0;
        aState.step.clear();
        aState.placeSeconds = ToSeconds(aSnapshot.profileElapsed);
        aState.runSeconds = ToSeconds(aSnapshot.place.runTime);
        aState.runWaitingSeconds = ToSeconds(aSnapshot.place.waitTime);
        aState.isRunEnded = aSnapshot.place.isEnded;
        aState.holdSeconds = ToSeconds(aSnapshot.holdTime);
        aState.hasStoppedPlace = aSnapshot.stoppedAt.has_value();
        aState.stoppedPlaceSeconds = ToSeconds(aSnapshot.stoppedAt.value_or(Control::Millis{0}));
        aState.profileLengthSeconds = ToSeconds(aSnapshot.profileLength);
        aState.placeSegment = static_cast<uint8_t>(aSnapshot.placeSegment);
        aState.isLidSwitchFitted = aSnapshot.isLidSwitchFitted;
        aState.isLidOpen = !aSnapshot.isLidClosed;
        aState.pauseLeftSeconds = ToSeconds(aSnapshot.pauseTimeLeft);
        aState.hasLidTimedOut = aSnapshot.hasLidTimedOut;

        if (aSnapshot.segment > 0U)
        {
            const Control::Millis start = Control::Millis(aTimeMs) - aSnapshot.profileElapsed;
            const Control::Millis end = start + aSnapshot.profileLength;
            aState.progStartMs = start.count();
            aState.progEndMs = end.count();
            (void)etl::to_string(aSnapshot.segment, aState.step);
            (void)aState.step.append(" of ");
            (void)etl::to_string(aSnapshot.segmentCount, aState.step, true);
        }

        aState.faultCode = static_cast<uint16_t>(aSnapshot.fault);
        aState.errorMessage.clear();
        if (aSnapshot.fault != Control::FaultCode::None)
        {
            FillError(aSnapshot, aState.errorMessage);
        }
    }

    LastRunData Describe(const Storage::LastRun& aRun, float aVoltage)
    {
        LastRunData data;
        data.endTimeMs = aRun.endTimeMs;
        data.timeSeconds = ToSeconds(aRun.time);
        data.hasEnergy = aRun.isCurrentCalibrated && (aVoltage > 0.0F);
        data.energy = data.hasEnergy ? Storage::ToEnergy(aRun.charge, aVoltage) : 0.0F;
        data.isEdited = aRun.isEdited;
        return data;
    }
}
