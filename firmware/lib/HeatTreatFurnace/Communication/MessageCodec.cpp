#include "MessageCodec.hpp"
#include <algorithm>
#include <etl/vector.h>

namespace HeatTreatFurnace::Communication
{
    namespace
    {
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

        auto programNameOffset = CreateOptionalString(builder, aState.programName.empty() ? nullptr : aState.programName.c_str());
        auto stepOffset = CreateOptionalString(builder, aState.step.empty() ? nullptr : aState.step.c_str());
        auto errorMessageOffset = CreateOptionalString(builder, aState.errorMessage.empty() ? nullptr : aState.errorMessage.c_str());

        ::Furnace::StateBuilder stateBuilder(builder);
        stateBuilder.add_mode(aState.mode);
        stateBuilder.add_profile_state(aState.profileState);
        stateBuilder.add_manual_state(aState.manualState);
        if (programNameOffset.o != 0)
        {
            stateBuilder.add_program_name(programNameOffset);
        }
        stateBuilder.add_kiln_temp(aState.kilnTemp);
        stateBuilder.add_set_temp(aState.setTemp);
        stateBuilder.add_env_temp(aState.envTemp);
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
        auto state = stateBuilder.Finish();

        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::State,
            state.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeProgramListResponse(
        uint32_t aRequestId,
        const ProgramList& aPrograms,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        etl::vector<flatbuffers::Offset<::Furnace::ProgramInfo>, MAX_PROGRAMS> programs;
        for (const ProgramInfo& program : aPrograms)
        {
            const auto name = builder.CreateString(program.name.c_str());
            const auto description = builder.CreateString(program.description.c_str());
            programs.push_back(::Furnace::CreateProgramInfo(builder, name, program.size, description));
        }
        auto programsVector = builder.CreateVector(programs.data(), programs.size());
        auto response = ::Furnace::CreateProgramListResponse(builder, programsVector);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::ProgramListResponse,
            response.Union());

        builder.Finish(envelope);
        return CopyToBuffer(builder, aOutBuffer);
    }

    size_t MessageCodec::EncodeProgramContentResponse(
        uint32_t aRequestId,
        const char* aName,
        const ProgramContent& aContent,
        etl::vector<uint8_t, MAX_MESSAGE_SIZE>& aOutBuffer)
    {
        flatbuffers::FlatBufferBuilder builder(INITIAL_BUILDER_SIZE);

        auto name = builder.CreateString(aName);
        auto content = builder.CreateString(aContent.c_str());
        auto response = ::Furnace::CreateProgramContentResponse(builder, name, content);
        auto envelope = ::Furnace::CreateServerEnvelope(
            builder,
            aRequestId,
            ::Furnace::ServerMessage::ProgramContentResponse,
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
} // namespace HeatTreatFurnace::Communication
