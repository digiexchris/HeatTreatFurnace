#include "MessageCodec.hpp"
#include "Communication/SnapshotConverter.hpp"
#include <algorithm>
#include <etl/vector.h>

namespace HeatTreatFurnace::Communication
{
    namespace
    {
        using StartupsOffset = flatbuffers::Offset<flatbuffers::Vector<flatbuffers::Offset<::Furnace::Startup>>>;

        [[nodiscard]] StartupsOffset BuildStartups(flatbuffers::FlatBufferBuilder& aBuilder, const Storage::FurnaceClock::Startups& someStartups)
        {
            etl::vector<flatbuffers::Offset<::Furnace::Startup>, Storage::FurnaceClock::MAX_STARTUPS> startups;
            for (const Storage::Startup& startup : someStartups)
            {
                startups.push_back(::Furnace::CreateStartup(aBuilder, startup.start, startup.zeroMs));
            }
            return aBuilder.CreateVector(startups.data(), startups.size());
        }

        constexpr size_t INITIAL_BUILDER_SIZE = 512U;

        /// Returns the message size, or 0 if it doesn't fit
        size_t CopyToBuffer(const flatbuffers::FlatBufferBuilder& aBuilder, etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
        {
            const auto size = static_cast<size_t>(aBuilder.GetSize());
            const bool fits = size <= aOutBuffer.max_size();

            aOutBuffer.clear();
            if (fits)
            {
                aOutBuffer.resize(size);
                (void)std::copy_n(aBuilder.GetBufferPointer(), size, aOutBuffer.begin());
            }

            return fits ? size : 0U;
        }

        flatbuffers::Offset<flatbuffers::String> CreateOptionalString(flatbuffers::FlatBufferBuilder& aBuilder, const char* aText)
        {
            flatbuffers::Offset<flatbuffers::String> offset;
            if (aText != nullptr)
            {
                offset = aBuilder.CreateString(aText);
            }
            return offset;
        }

        flatbuffers::Offset<::Furnace::LastRun> CreateLastRun(flatbuffers::FlatBufferBuilder& aBuilder, const std::optional<LastRunData>& aRun)
        {
            flatbuffers::Offset<::Furnace::LastRun> offset;
            if (aRun.has_value())
            {
                offset = ::Furnace::CreateLastRun(aBuilder, aRun->timeSeconds, aRun->hasEnergy, aRun->energy, aRun->endTimeMs, aRun->isEdited);
            }
            return offset;
        }
    }

    DecodedClientMessage MessageCodec::DecodeClientEnvelope(const uint8_t* aData, size_t aLen)
    {
        DecodedClientMessage result;

        if ((aData == nullptr) || (aLen == 0U))
        {
            return result;
        }

        flatbuffers::Verifier verifier(aData, aLen);
        if (!verifier.VerifyBuffer<::Furnace::ClientEnvelope>())
        {
            return result;
        }

        result.envelope = flatbuffers::GetRoot<::Furnace::ClientEnvelope>(aData);
        if (result.envelope == nullptr)
        {
            return result;
        }

        result.requestId = result.envelope->request_id();
        result.messageType = result.envelope->message_type();
        result.isValid = true;

        return result;
    }

    size_t MessageCodec::EncodeAck(
        uint32_t aRequestId,
        bool aSuccess,
        const char* aError,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        auto errorOffset = CreateOptionalString(builder, aError);
        auto ack = ::Furnace::CreateAck(builder, aSuccess, aRequestId, errorOffset);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::Ack,
            ack.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeError(
        uint32_t aRequestId,
        int32_t aCode,
        const char* aMessage,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        auto messageOffset = builder.CreateString((aMessage != nullptr) ? aMessage : "");
        auto error = ::Furnace::CreateError(builder, aCode, messageOffset);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::Error,
            error.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeState(
        uint32_t aRequestId,
        const FurnaceStateData& aState,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        auto profileNameOffset = CreateOptionalString(builder, aState.profileName.empty() ? nullptr : aState.profileName.c_str());
        auto stepOffset = CreateOptionalString(builder, aState.step.empty() ? nullptr : aState.step.c_str());
        auto errorMessageOffset = CreateOptionalString(builder, aState.errorMessage.empty() ? nullptr : aState.errorMessage.c_str());

        const auto lastRunOffset = CreateLastRun(builder, aState.lastRun);

        const auto conditions = builder.CreateVector(aState.simulatedConditions.data(), aState.simulatedConditions.size());
        ::Furnace::StateBuilder stateBuilder(builder);
        stateBuilder.add_mode(aState.mode);
        stateBuilder.add_profile_state(aState.profileState);
        stateBuilder.add_manual_state(aState.manualState);
        if (profileNameOffset.o != 0)
        {
            stateBuilder.add_profile_name(profileNameOffset);
        }
        stateBuilder.add_kiln_temp(aState.kilnTemp);
        stateBuilder.add_set_temp(aState.setTemp);
        stateBuilder.add_board_temp(aState.boardTemp);
        stateBuilder.add_case_temp(aState.caseTemp);
        stateBuilder.add_heat_percent(aState.heatPercent);
        stateBuilder.add_temp_change(aState.tempChange);
        if (stepOffset.o != 0)
        {
            stateBuilder.add_step(stepOffset);
        }
        stateBuilder.add_prog_start_ms(aState.progStartMs);
        stateBuilder.add_prog_end_ms(aState.progEndMs);
        stateBuilder.add_curr_time_ms(aState.currTimeMs);
        stateBuilder.add_clock_ms(aState.clockMs);
        stateBuilder.add_time_source(aState.timeSource);
        stateBuilder.add_simulated_internet(aState.hasSimulatedInternet);
        if (errorMessageOffset.o != 0)
        {
            stateBuilder.add_error_message(errorMessageOffset);
        }
        stateBuilder.add_is_simulator(aState.isSimulator);
        stateBuilder.add_time_scale(aState.timeScale);
        stateBuilder.add_allowed_commands(aState.allowedCommands);
        stateBuilder.add_fault_code(aState.faultCode);
        stateBuilder.add_waiting_for_temperature(aState.isWaitingForTemperature);
        stateBuilder.add_heater_contactor_closed(aState.isK1Closed);
        stateBuilder.add_main_contactor_closed(aState.isK2Closed);
        stateBuilder.add_element_current(aState.elementCurrent);
        stateBuilder.add_current_calibrated(aState.isCurrentCalibrated);
        stateBuilder.add_simulated_faults(aState.simulatedFaults);
        stateBuilder.add_simulated_conditions(conditions);
        stateBuilder.add_self_test_step(aState.selfTestStep);
        stateBuilder.add_energy_kwh(aState.energy);
        stateBuilder.add_is_restored(aState.isRestored);
        stateBuilder.add_restored_kiln_temp(aState.restoredKilnTemp);
        stateBuilder.add_place_s(aState.placeSeconds);
        stateBuilder.add_has_stopped_place(aState.hasStoppedPlace);
        stateBuilder.add_stopped_place_s(aState.stoppedPlaceSeconds);
        stateBuilder.add_profile_length_s(aState.profileLengthSeconds);
        stateBuilder.add_place_segment(aState.placeSegment);
        stateBuilder.add_lid_open(aState.isLidOpen);
        stateBuilder.add_pause_left_s(aState.pauseLeftSeconds);
        stateBuilder.add_lid_timed_out(aState.hasLidTimedOut);
        stateBuilder.add_lid_switch_fitted(aState.isLidSwitchFitted);
        stateBuilder.add_start_ms(aState.startTimeMs);
        stateBuilder.add_run_time_s(aState.runSeconds);
        stateBuilder.add_run_waiting_s(aState.runWaitingSeconds);
        stateBuilder.add_hold_time_s(aState.holdSeconds);
        stateBuilder.add_run_ended(aState.isRunEnded);
        stateBuilder.add_voltage_known(aState.isVoltageKnown);
        stateBuilder.add_power_kw(aState.powerKw);
        stateBuilder.add_learning_current(aState.isLearningCurrent);
        stateBuilder.add_ageing_percent(aState.ageingPercent);
        stateBuilder.add_drift_percent(aState.driftPercent);
        stateBuilder.add_last_fault_code(aState.lastFaultCode);
        stateBuilder.add_equipment(aState.equipment);
        stateBuilder.add_ssr_report_number(aState.ssrReportNumber);
        stateBuilder.add_ssr_report_ms(aState.ssrReportMs);
        stateBuilder.add_ssr_on_ms(aState.ssrOnMs);
        stateBuilder.add_ssr_on_current(aState.ssrOnCurrent);
        if (lastRunOffset.o != 0)
        {
            stateBuilder.add_last_run(lastRunOffset);
        }
        auto state = stateBuilder.Finish();

        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::State,
            state.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeProfileListResponse(
        uint32_t aRequestId,
        const Storage::ProfileList& aProfiles,
        float aVoltage,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        etl::vector<flatbuffers::Offset<::Furnace::ProfileInfo>, Storage::MAX_PROFILES> profiles;
        for (const Storage::ProfileInfo& profile : aProfiles)
        {
            const auto name = builder.CreateString(profile.name.c_str());
            const auto description = builder.CreateString(profile.description.c_str());
            std::optional<LastRunData> lastRun;
            if (profile.lastRun.has_value())
            {
                lastRun = Describe(*profile.lastRun, aVoltage);
            }
            const auto lastRunOffset = CreateLastRun(builder, lastRun);
            profiles.push_back(::Furnace::CreateProfileInfo(builder, name, profile.size, description, lastRunOffset,
                                                                    static_cast<uint32_t>(profile.length.count()), profile.highestTemp));
        }
        auto profilesVector = builder.CreateVector(profiles.data(), profiles.size());
        auto response = ::Furnace::CreateProfileListResponse(builder, profilesVector);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::ProfileListResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeProfileContentResponse(
        uint32_t aRequestId,
        const char* aName,
        const Storage::ProfileContent& aContent,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        auto name = builder.CreateString(aName);
        auto content = builder.CreateString(aContent.c_str());
        auto response = ::Furnace::CreateProfileContentResponse(builder, name, content);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::ProfileContentResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodePreferencesResponse(
        uint32_t aRequestId,
        const char* aJson,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        auto jsonOffset = builder.CreateString(aJson);
        auto response = ::Furnace::CreatePreferencesResponse(builder, jsonOffset);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::PreferencesResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeBackupResponse(
        uint32_t aRequestId,
        const etl::string_view& aCalibration,
        const etl::string_view& someElements,
        const etl::string_view& someLastRuns,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);
        const auto calibration = builder.CreateString(aCalibration.data(), aCalibration.size());
        const auto elements = builder.CreateString(someElements.data(), someElements.size());
        const auto lastRuns = builder.CreateString(someLastRuns.data(), someLastRuns.size());
        const auto response = ::Furnace::CreateBackupResponse(builder, calibration, elements, lastRuns);
        builder.Finish(::Furnace::CreateServerEnvelope(builder, aRequestId, ::Furnace::ServerMessage::BackupResponse, response.Union()));
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeDebugInfoResponse(
        uint32_t aRequestId,
        const char* aJson,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        auto jsonOffset = builder.CreateString(aJson);
        auto response = ::Furnace::CreateDebugInfoResponse(builder, jsonOffset);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::DebugInfoResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeHistoryResponse(
        uint32_t aRequestId,
        const Storage::HistoryStore& aHistory,
        const Storage::FurnaceClock::Startups& someStartups,
        const Storage::HistoryPage& aPage,
        bool aHasMore,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        constexpr float TENTH = 0.1F;
        etl::vector<flatbuffers::Offset<::Furnace::HistoryPoint>, Storage::HISTORY_PAGE> points;
        for (const Storage::HistoryPoint& point : aPage)
        {
            ::Furnace::HistoryPointBuilder pointBuilder(builder);
            pointBuilder.add_clock_s(point.time);
            pointBuilder.add_kiln_temp(static_cast<float>(point.kilnTemp) * TENTH);
            pointBuilder.add_set_temp(static_cast<float>(point.targetTemp) * TENTH);
            pointBuilder.add_case_temp(static_cast<float>(point.caseTemp) * TENTH);
            pointBuilder.add_element_current(static_cast<float>(point.current) * TENTH);
            pointBuilder.add_heat_percent(point.power);
            pointBuilder.add_place_s(point.place);
            pointBuilder.add_has_place(point.hasPlace);
            pointBuilder.add_waiting(point.isWaiting);
            pointBuilder.add_lid_open(point.isLidOpen);
            points.push_back(pointBuilder.Finish());
        }
        const auto pointsVector = builder.CreateVector(points.data(), points.size());

        const auto startups = BuildStartups(builder, someStartups);

        ::Furnace::HistoryResponseBuilder responseBuilder(builder);
        responseBuilder.add_startups(startups);
        responseBuilder.add_interval_ms(static_cast<uint32_t>(aHistory.GetInterval().count()));
        responseBuilder.add_max_age_ms(static_cast<uint32_t>(aHistory.GetMaxAge().count()));
        responseBuilder.add_data(pointsVector);
        responseBuilder.add_has_more(aHasMore);
        const auto response = responseBuilder.Finish();
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::HistoryResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeLogListResponse(
        uint32_t aRequestId,
        Storage::LogStore& aLogs,
        const Storage::FurnaceClock& aClock,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        etl::vector<flatbuffers::Offset<::Furnace::LogInfo>, Storage::MAX_FILES> logs;
        for (const Storage::FileInfo& log : aLogs.GetList())
        {
            Storage::LogTime time;
            aLogs.GetStart(etl::string_view(log.name), aClock, time);
            const auto start = builder.CreateString(time.c_str());
            const auto name = builder.CreateString(log.name.c_str());
            logs.push_back(::Furnace::CreateLogInfo(builder, name, log.size, start));
        }
        const auto logsVector = builder.CreateVector(logs.data(), logs.size());
        const auto response = ::Furnace::CreateLogListResponse(builder, logsVector);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::LogListResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeLogContentResponse(
        uint32_t aRequestId,
        const char* aName,
        const Storage::FurnaceClock::Startups& someStartups,
        const LogPart& aContent,
        uint32_t aOffset,
        uint32_t aSize,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        const auto name = builder.CreateString(aName);
        const auto content = builder.CreateString(aContent.c_str());
        const auto startups = BuildStartups(builder, someStartups);
        const auto response = ::Furnace::CreateLogContentResponse(builder, name, content, aOffset, aSize, startups);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::LogContentResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }
} // namespace HeatTreatFurnace::Communication
