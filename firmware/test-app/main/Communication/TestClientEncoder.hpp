#pragma once

#include <string>
#include "Communication/Generated/furnace_generated.h"
#include "Communication/MessageCodec.hpp"
#include <etl/vector.h>

namespace HeatTreatFurnace::Test
{
    /// What a page sends to restore a backup
    struct Backup
    {
        std::string preferences;
        std::string calibration;
        std::string elements;
        std::string last_runs;
        bool check_only = false;
    };

    /**
     * @brief Helper class for encoding client messages in tests
     *
     * Mirrors the frontend encoding pattern for creating test messages.
     */
    class TestClientEncoder
    {
    public:
        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeStartCommand(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(64);

            auto cmd = ::Furnace::CreateStartCommand(builder);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::StartCommand,
                cmd.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeJumpCommand(uint32_t aRequestId, uint32_t someSeconds)
        {
            flatbuffers::FlatBufferBuilder builder(64);

            auto cmd = ::Furnace::CreateJumpCommand(builder, someSeconds);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::JumpCommand,
                cmd.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeStopCommand(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(32);

            auto cmd = ::Furnace::CreateStopCommand(builder);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::StopCommand,
                cmd.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeLoadCommand(uint32_t aRequestId, const char* aProfile)
        {
            flatbuffers::FlatBufferBuilder builder(128);

            auto profileOffset = builder.CreateString(aProfile);
            auto cmd = ::Furnace::CreateLoadCommand(builder, profileOffset);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::LoadCommand,
                cmd.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeUnloadCommand(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(32);

            auto cmd = ::Furnace::CreateUnloadCommand(builder);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::UnloadCommand,
                cmd.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetTempCommand(uint32_t aRequestId, float aTemperature)
        {
            flatbuffers::FlatBufferBuilder builder(48);

            auto cmd = ::Furnace::CreateSetTempCommand(builder, aTemperature);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::SetTempCommand,
                cmd.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetModeCommand(uint32_t aRequestId, ::Furnace::FurnaceMode aMode)
        {
            flatbuffers::FlatBufferBuilder builder(32);

            auto cmd = ::Furnace::CreateSetModeCommand(builder, aMode);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::SetModeCommand,
                cmd.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeListProfilesRequest(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(32);

            auto req = ::Furnace::CreateListProfilesRequest(builder);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::ListProfilesRequest,
                req.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeGetPreferencesRequest(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(32);

            auto req = ::Furnace::CreateGetPreferencesRequest(builder);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::GetPreferencesRequest,
                req.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeGetDebugInfoRequest(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(32);

            auto req = ::Furnace::CreateGetDebugInfoRequest(builder);
            auto envelope = ::Furnace::CreateClientEnvelope(
                builder,
                aRequestId,
                ::Furnace::ClientMessage::GetDebugInfoRequest,
                req.Union());

            builder.Finish(envelope);
            return ToVector(builder);
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeGetProfileRequest(uint32_t aRequestId, const char* aName)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            const auto name = builder.CreateString(aName);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::GetProfileRequest, ::Furnace::CreateGetProfileRequest(builder, name).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeClearFaultCommand(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(32);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::ClearFaultCommand, ::Furnace::CreateClearFaultCommand(builder).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeCalibrateCurrentCommand(uint32_t aRequestId, float aCurrent)
        {
            flatbuffers::FlatBufferBuilder builder(32);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::CalibrateCurrentCommand, ::Furnace::CreateCalibrateCurrentCommand(builder, aCurrent).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeLearnCurrentCommand(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(64);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::LearnCurrentCommand, ::Furnace::CreateLearnCurrentCommand(builder).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeDismissDriftCommand(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(64);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::DismissDriftCommand, ::Furnace::CreateDismissDriftCommand(builder).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetSimulatedFaultCommand(uint32_t aRequestId, ::Furnace::SimulatedFault aFault, bool anIsActive)
        {
            flatbuffers::FlatBufferBuilder builder(32);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SetSimulatedFaultCommand,
                          ::Furnace::CreateSetSimulatedFaultCommand(builder, aFault, anIsActive).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetLidCommand(uint32_t aRequestId, bool anIsOpen)
        {
            flatbuffers::FlatBufferBuilder builder(32);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SetLidCommand, ::Furnace::CreateSetLidCommand(builder, anIsOpen).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodePressButtonCommand(uint32_t aRequestId, ::Furnace::FurnaceButton aButton)
        {
            flatbuffers::FlatBufferBuilder builder(32);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::PressButtonCommand, ::Furnace::CreatePressButtonCommand(builder, aButton).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetTimeScaleCommand(uint32_t aRequestId, float aScale)
        {
            flatbuffers::FlatBufferBuilder builder(32);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SetTimeScaleCommand, ::Furnace::CreateSetTimeScaleCommand(builder, aScale).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeListLogsRequest(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::ListLogsRequest, ::Furnace::CreateListLogsRequest(builder).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeGetLogRequest(uint32_t aRequestId, const char* aName, uint32_t anOffset)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            const auto name = builder.CreateString(aName);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::GetLogRequest, ::Furnace::CreateGetLogRequest(builder, name, anOffset).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetInternetCommand(uint32_t aRequestId, bool anIsConnected)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SetInternetCommand, ::Furnace::CreateSetInternetCommand(builder, anIsConnected).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetSimulatedConditionCommand(uint32_t aRequestId, ::Furnace::SimulatedCondition aCondition, float aValue)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SetSimulatedConditionCommand, ::Furnace::CreateSetSimulatedConditionCommand(builder, aCondition, aValue).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSetClockCommand(uint32_t aRequestId, int64_t aTimeMs)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SetClockCommand, ::Furnace::CreateSetClockCommand(builder, aTimeMs).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeHistoryRequest(uint32_t aRequestId, uint32_t aSince, int aLimit)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::HistoryRequest, ::Furnace::CreateHistoryRequest(builder, aSince, aLimit).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSavePreferencesRequest(uint32_t aRequestId, const char* aJson)
        {
            flatbuffers::FlatBufferBuilder builder(1024);
            const auto json = builder.CreateString(aJson);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SavePreferencesRequest, ::Furnace::CreateSavePreferencesRequest(builder, json).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeGetBackupRequest(uint32_t aRequestId)
        {
            flatbuffers::FlatBufferBuilder builder(64);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::GetBackupRequest, ::Furnace::CreateGetBackupRequest(builder).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeRestoreBackupRequest(uint32_t aRequestId, const Backup& aBackup)
        {
            flatbuffers::FlatBufferBuilder builder(1024);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::RestoreBackupRequest,
                          ::Furnace::CreateRestoreBackupRequestDirect(builder, aBackup.preferences.c_str(), aBackup.calibration.c_str(), aBackup.elements.c_str(),
                                                                      aBackup.last_runs.c_str(), aBackup.check_only).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeSaveProfileRequest(uint32_t aRequestId, const char* aName, const char* aContent)
        {
            flatbuffers::FlatBufferBuilder builder(1024);
            const auto name = builder.CreateString(aName);
            const auto content = builder.CreateString(aContent);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::SaveProfileRequest, ::Furnace::CreateSaveProfileRequest(builder, name, content).Union());
        }

        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> EncodeDeleteProfileRequest(uint32_t aRequestId, const char* aName)
        {
            flatbuffers::FlatBufferBuilder builder(128);
            const auto name = builder.CreateString(aName);
            return Finish(builder, aRequestId, ::Furnace::ClientMessage::DeleteProfileRequest, ::Furnace::CreateDeleteProfileRequest(builder, name).Union());
        }

        /// Any message, even one that a real client would never send
        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> Finish(
            flatbuffers::FlatBufferBuilder& aBuilder, uint32_t aRequestId, ::Furnace::ClientMessage aType, flatbuffers::Offset<void> aMessage)
        {
            aBuilder.Finish(::Furnace::CreateClientEnvelope(aBuilder, aRequestId, aType, aMessage));
            return ToVector(aBuilder);
        }

    private:
        static etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> ToVector(flatbuffers::FlatBufferBuilder& aBuilder)
        {
            auto* ptr = aBuilder.GetBufferPointer();
            auto size = aBuilder.GetSize();
            etl::vector<uint8_t, Communication::MAX_MESSAGE_SIZE> result;
            result.assign(ptr, ptr + size);
            return result;
        }
    };
} // namespace HeatTreatFurnace::Test
