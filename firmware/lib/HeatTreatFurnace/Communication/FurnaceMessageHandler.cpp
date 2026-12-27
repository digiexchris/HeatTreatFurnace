#include "FurnaceMessageHandler.hpp"
#include "Furnace/Events.hpp"

namespace HeatTreatFurnace::Communication
{
    FurnaceMessageHandler::FurnaceMessageHandler(
        Furnace::FurnaceFsm& aFsm,
        ITransport& aTransport,
        IStateProvider& aStateProvider,
        IProfileLoader& aProfileLoader,
        Log::LogService& aLogger)
        : IMessageHandler()
          , myFsm(aFsm)
          , myTransport(aTransport)
          , myStateProvider(aStateProvider)
          , myProfileLoader(aProfileLoader)
          , myLogger(aLogger)
    {
    }

    void FurnaceMessageHandler::HandleMessage(uint32_t aClientId, const uint8_t* aData, size_t aLen)
    {
        auto decoded = MessageCodec::DecodeClientEnvelope(aData, aLen);
        if (!decoded.isValid)
        {
            myLogger.Log(Log::LogLevel::Warn, "MsgHandler", "Invalid message received from client {}", aClientId);
            PrivSendError(0U, aClientId, ErrorCode::BadRequest, "Invalid message format");
            return;
        }

        const auto requestId = decoded.requestId;
        const auto* envelope = decoded.envelope;

        switch (decoded.messageType)
        {
        case ::Furnace::ClientMessage::StartCommand:
            PrivHandleStartCommand(requestId, aClientId, envelope->message_as_StartCommand());
            break;

        case ::Furnace::ClientMessage::StopCommand:
            PrivHandleStopCommand(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::LoadCommand:
            PrivHandleLoadCommand(requestId, aClientId, envelope->message_as_LoadCommand());
            break;

        case ::Furnace::ClientMessage::UnloadCommand:
            PrivHandleUnloadCommand(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::SetTempCommand:
            PrivHandleSetTempCommand(requestId, aClientId, envelope->message_as_SetTempCommand());
            break;

        case ::Furnace::ClientMessage::SetModeCommand:
            PrivHandleSetModeCommand(requestId, aClientId, envelope->message_as_SetModeCommand());
            break;

        case ::Furnace::ClientMessage::SetTimeScaleCommand:
            PrivHandleSetTimeScaleCommand(requestId, aClientId, envelope->message_as_SetTimeScaleCommand());
            break;

        case ::Furnace::ClientMessage::HistoryRequest:
            PrivHandleHistoryRequest(requestId, aClientId, envelope->message_as_HistoryRequest());
            break;

        case ::Furnace::ClientMessage::ListProgramsRequest:
            PrivHandleListProgramsRequest(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::GetProgramRequest:
            PrivHandleGetProgramRequest(requestId, aClientId, envelope->message_as_GetProgramRequest());
            break;

        case ::Furnace::ClientMessage::SaveProgramRequest:
            PrivHandleSaveProgramRequest(requestId, aClientId, envelope->message_as_SaveProgramRequest());
            break;

        case ::Furnace::ClientMessage::DeleteProgramRequest:
            PrivHandleDeleteProgramRequest(requestId, aClientId, envelope->message_as_DeleteProgramRequest());
            break;

        case ::Furnace::ClientMessage::GetPreferencesRequest:
            PrivHandleGetPreferencesRequest(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::SavePreferencesRequest:
            PrivHandleSavePreferencesRequest(requestId, aClientId, envelope->message_as_SavePreferencesRequest());
            break;

        case ::Furnace::ClientMessage::GetDebugInfoRequest:
            PrivHandleGetDebugInfoRequest(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::ListLogsRequest:
            PrivHandleListLogsRequest(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::GetLogRequest:
            PrivHandleGetLogRequest(requestId, aClientId, envelope->message_as_GetLogRequest());
            break;

        case ::Furnace::ClientMessage::NONE:
        default:
            myLogger.Log(Log::LogLevel::Warn, "MsgHandler", "Unknown message type: {}",
                         static_cast<int>(decoded.messageType));
            PrivSendError(requestId, aClientId, ErrorCode::BadRequest, "Unknown message type");
            break;
        }
    }

    void FurnaceMessageHandler::BroadcastState()
    {
        auto stateData = myStateProvider.GetCurrentState();
        auto size = MessageCodec::EncodeState(0U, stateData, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Broadcast(myEncodeBuffer.data(), size);
        }
    }

    void FurnaceMessageHandler::PrivHandleStartCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::StartCommand* aCmd)
    {
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "StartCommand received");

        bool accepted = true;

        if (aCmd != nullptr)
        {
            const auto segment = aCmd->segment();
            const auto minute = aCmd->minute();

            if ((segment > 0) || (minute > 0))
            {
                const Furnace::EvtProfileSetNextSegment segmentEvt(static_cast<uint16_t>(segment), std::chrono::minutes(minute));
                accepted = myFsm.Post(segmentEvt);
            }
        }

        const Furnace::EvtProfileStart evt;
        if (accepted)
        {
            accepted = myFsm.Post(evt);
        }
        PrivSendPostResult(aRequestId, aClientId, accepted);
    }

    void FurnaceMessageHandler::PrivHandleStopCommand(uint32_t aRequestId, uint32_t aClientId)
    {
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "StopCommand received");

        const Furnace::EvtProfileStop evt;
        PrivSendPostResult(aRequestId, aClientId, myFsm.Post(evt));
    }

    void FurnaceMessageHandler::PrivHandleLoadCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::LoadCommand* aCmd)
    {
        if ((aCmd == nullptr) || (aCmd->program() == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Missing program name");
            return;
        }

        const char* programName = aCmd->program()->c_str();
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "LoadCommand received for: {}", programName);

        Furnace::Profile profile;
        if (!myProfileLoader.LoadProfile(programName, profile))
        {
            PrivSendAck(aRequestId, aClientId, false, "Profile not found");
            return;
        }

        const Furnace::EvtProfileLoad evt(profile);
        PrivSendPostResult(aRequestId, aClientId, myFsm.Post(evt));
    }

    void FurnaceMessageHandler::PrivHandleUnloadCommand(uint32_t aRequestId, uint32_t aClientId)
    {
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "UnloadCommand received");

        const Furnace::EvtProfileClear evt;
        PrivSendPostResult(aRequestId, aClientId, myFsm.Post(evt));
    }

    void FurnaceMessageHandler::PrivHandleSetTempCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetTempCommand* aCmd)
    {
        if (aCmd == nullptr)
        {
            PrivSendAck(aRequestId, aClientId, false, "Invalid SetTempCommand");
            return;
        }

        float temp = aCmd->temperature();
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "SetTempCommand received: {} C", temp);

        const Furnace::EvtManualSetTemp evt(temp);
        PrivSendPostResult(aRequestId, aClientId, myFsm.Post(evt));
    }

    void FurnaceMessageHandler::PrivHandleSetModeCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetModeCommand* aCmd)
    {
        if (aCmd == nullptr)
        {
            PrivSendAck(aRequestId, aClientId, false, "Invalid SetModeCommand");
            return;
        }

        auto mode = aCmd->mode();
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "SetModeCommand received: {}",
                     ::Furnace::EnumNameFurnaceMode(mode));

        switch (mode)
        {
        case ::Furnace::FurnaceMode::Off:
            {
                const Furnace::EvtModeOff evt;
                PrivSendPostResult(aRequestId, aClientId, myFsm.Post(evt));
                break;
            }
        case ::Furnace::FurnaceMode::Profile:
            {
                const Furnace::EvtModeProfile evt;
                PrivSendPostResult(aRequestId, aClientId, myFsm.Post(evt));
                break;
            }
        case ::Furnace::FurnaceMode::Manual:
            {
                const Furnace::EvtModeManual evt;
                PrivSendPostResult(aRequestId, aClientId, myFsm.Post(evt));
                break;
            }
        case ::Furnace::FurnaceMode::Error:
        default:
            PrivSendAck(aRequestId, aClientId, false, "Cannot manually set Error mode");
            break;
        }
    }

    void FurnaceMessageHandler::PrivHandleSetTimeScaleCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetTimeScaleCommand*)
    {
        // Simulator-only command - not implemented in firmware
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "SetTimeScaleCommand ignored (simulator only)");
        PrivSendAck(aRequestId, aClientId, true);
    }

    void FurnaceMessageHandler::PrivHandleHistoryRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::HistoryRequest*)
    {
        // TODO: Implement history retrieval
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "HistoryRequest - not implemented");
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "History not implemented");
    }

    void FurnaceMessageHandler::PrivHandleListProgramsRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        // TODO: Implement program listing from storage
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "ListProgramsRequest - returning empty list");
        auto size = MessageCodec::EncodeProgramListResponse(aRequestId, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), size);
        }
    }

    void FurnaceMessageHandler::PrivHandleGetProgramRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::GetProgramRequest*)
    {
        // TODO: Implement program retrieval from storage
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "GetProgramRequest - not implemented");
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "GetProgram not implemented");
    }

    void FurnaceMessageHandler::PrivHandleSaveProgramRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SaveProgramRequest*)
    {
        // TODO: Implement program saving to storage
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "SaveProgramRequest - not implemented");
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "SaveProgram not implemented");
    }

    void FurnaceMessageHandler::PrivHandleDeleteProgramRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::DeleteProgramRequest*)
    {
        // TODO: Implement program deletion from storage
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "DeleteProgramRequest - not implemented");
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "DeleteProgram not implemented");
    }

    void FurnaceMessageHandler::PrivHandleGetPreferencesRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        // Return placeholder preferences
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "GetPreferencesRequest - returning placeholder");
        constexpr const char* placeholderPrefs = R"({"placeholder": true})";
        auto size = MessageCodec::EncodePreferencesResponse(aRequestId, placeholderPrefs, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), size);
        }
    }

    void FurnaceMessageHandler::PrivHandleSavePreferencesRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SavePreferencesRequest*)
    {
        // TODO: Implement preferences saving
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "SavePreferencesRequest - not implemented");
        PrivSendAck(aRequestId, aClientId, true); // Pretend success
    }

    void FurnaceMessageHandler::PrivHandleGetDebugInfoRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        // Return placeholder debug info
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "GetDebugInfoRequest - returning placeholder");
        constexpr const char* placeholderDebug = R"({"version": "1.0.0", "uptime_ms": 0})";
        auto size = MessageCodec::EncodeDebugInfoResponse(aRequestId, placeholderDebug, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), size);
        }
    }

    void FurnaceMessageHandler::PrivHandleListLogsRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        // TODO: Implement log listing
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "ListLogsRequest - not implemented");
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "ListLogs not implemented");
    }

    void FurnaceMessageHandler::PrivHandleGetLogRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::GetLogRequest*)
    {
        // TODO: Implement log retrieval
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "GetLogRequest - not implemented");
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "GetLog not implemented");
    }

    void FurnaceMessageHandler::PrivSendPostResult(uint32_t aRequestId, uint32_t aClientId, bool aPosted)
    {
        PrivSendAck(aRequestId, aClientId, aPosted, aPosted ? nullptr : "Event queue full");
    }

    void FurnaceMessageHandler::PrivSendAck(uint32_t aRequestId, uint32_t aClientId, bool aSuccess, const char* aError)
    {
        auto size = MessageCodec::EncodeAck(aRequestId, aSuccess, aError, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), size);
        }
    }

    void FurnaceMessageHandler::PrivSendError(uint32_t aRequestId, uint32_t aClientId, int32_t aCode, const char* aMessage)
    {
        auto size = MessageCodec::EncodeError(aRequestId, aCode, aMessage, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), size);
        }
    }
} // namespace HeatTreatFurnace::Communication
