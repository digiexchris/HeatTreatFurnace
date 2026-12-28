#include "Communication/SnapshotConverter.hpp"

#include "Communication/Messages.hpp"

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
        [[nodiscard]] ::Furnace::Equipment ToMessage(Text::Equipment anEquipment)
        {
            ::Furnace::Equipment equipment = ::Furnace::Equipment::Furnace;
            if (anEquipment == Text::Equipment::Kiln)
            {
                equipment = ::Furnace::Equipment::Kiln;
            }
            if (anEquipment == Text::Equipment::Oven)
            {
                equipment = ::Furnace::Equipment::Oven;
            }
            return equipment;
        }

        /// Something may still be heating, although K2 should have cut the power
        [[nodiscard]] bool IsPowerStuck(Control::FaultCode aCode)
        {
            return (aCode == Control::FaultCode::SsrStuckOn) || (aCode == Control::FaultCode::K1NotBlocking) ||
                   (aCode == Control::FaultCode::K1DidNotOpen) || (aCode == Control::FaultCode::K2DidNotOpen);
        }

        /// For example "Error 103: Case over maximum temperature". The readings are in the log
        void FillError(const Control::Snapshot& aSnapshot, Text::Equipment anEquipment, etl::istring& aText)
        {
            AppendFault(aText, aSnapshot.fault, aSnapshot.faultRecord.readings, anEquipment);

            if (aSnapshot.followingFault != Control::FaultCode::None)
            {
                (void)aText.append(". Then ");
                AppendFault(aText, aSnapshot.followingFault, aSnapshot.readings, anEquipment);
            }
            if (IsPowerStuck(aSnapshot.fault) || IsPowerStuck(aSnapshot.followingFault))
            {
                (void)aText.append(". Switch off at the disconnect now.");
            }
        }
    }

    void FillState(const Control::Snapshot& aSnapshot, int64_t aTimeMs, Text::Equipment anEquipment, FurnaceStateData& aState)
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
        aState.isLearningCurrent = aSnapshot.isLearningCurrent;
        constexpr float PERCENT = 100.0F;
        aState.ageingPercent = aSnapshot.elements.ageing * PERCENT;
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
            aState.progStartMs = (aTimeMs > 0) ? start.count() : 0;
            aState.progEndMs = (aTimeMs > 0) ? end.count() : 0;
            (void)etl::to_string(aSnapshot.segment, aState.step);
            (void)aState.step.append(" of ");
            (void)etl::to_string(aSnapshot.segmentCount, aState.step, true);
        }

        aState.equipment = ToMessage(anEquipment);
        aState.faultCode = static_cast<uint16_t>(aSnapshot.fault);
        aState.errorMessage.clear();
        if (aSnapshot.fault != Control::FaultCode::None)
        {
            FillError(aSnapshot, anEquipment, aState.errorMessage);
        }
    }

    ::Furnace::TimeSource ToMessage(Storage::TimeSource aSource)
    {
        ::Furnace::TimeSource source = ::Furnace::TimeSource::None;
        switch (aSource)
        {
        case Storage::TimeSource::Browser:
            source = ::Furnace::TimeSource::Browser;
            break;
        case Storage::TimeSource::Internet:
            source = ::Furnace::TimeSource::Internet;
            break;
        case Storage::TimeSource::None:
        default:
            break;
        }
        return source;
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
