#include "FurnaceMessageHandler.hpp"

#include <etl/algorithm.h>
#include <etl/iterator.h>

namespace HeatTreatFurnace::Communication
{
    FurnaceMessageHandler::FurnaceMessageHandler(
        Control::Mailbox& aMailbox,
        ITransport& aTransport,
        IStateProvider& aStateProvider,
        IProfileLoader& aProfileLoader,
        Log::LogService& aLogger,
        ISimulatorControls* aSimulator)
        : IMessageHandler()
          , myMailbox(aMailbox)
          , myTransport(aTransport)
          , myStateProvider(aStateProvider)
          , myProfileLoader(aProfileLoader)
          , myLogger(aLogger)
          , mySimulator(aSimulator)
          , myWaiting()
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

        case ::Furnace::ClientMessage::ClearFaultCommand:
            myLogger.Log(Log::LogLevel::Info, "MsgHandler", "ClearFaultCommand received");
            PrivSubmit(requestId, aClientId, Control::CommandId::ClearFault);
            break;

        case ::Furnace::ClientMessage::CalibrateCurrentCommand:
            PrivHandleCalibrateCurrentCommand(requestId, aClientId, envelope->message_as_CalibrateCurrentCommand());
            break;

        case ::Furnace::ClientMessage::SetSimulatedFaultCommand:
            PrivHandleSetSimulatedFaultCommand(requestId, aClientId, envelope->message_as_SetSimulatedFaultCommand());
            break;

        case ::Furnace::ClientMessage::PressButtonCommand:
            PrivHandlePressButtonCommand(requestId, aClientId, envelope->message_as_PressButtonCommand());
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

    void FurnaceMessageHandler::SendReplies()
    {
        Control::Reply reply;

        while (myMailbox.TakeReply(reply))
        {
            const auto index = static_cast<std::size_t>(reply.ticket);
            if (index < myWaiting.size())
            {
                Waiting& waiting = myWaiting.at(index);
                const bool isAccepted = reply.result == Control::Result::Accepted;
                waiting.isUsed = false;
                PrivSendAck(waiting.requestId, waiting.clientId, isAccepted, isAccepted ? nullptr : Control::ToText(reply.result));
            }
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

        const std::int32_t segment = (aCmd != nullptr) ? aCmd->segment() : 0;
        const std::int32_t minute = (aCmd != nullptr) ? aCmd->minute() : 0;
        constexpr std::int32_t MAX_POSITION = 65535;

        if ((segment < 0) || (segment > MAX_POSITION) || (minute < 0) || (minute > MAX_POSITION))
        {
            PrivSendAck(aRequestId, aClientId, false, Control::ToText(Control::Result::InvalidPosition));
        }
        else
        {
            Control::Command command;
            command.id = Control::CommandId::Start;
            command.segment = static_cast<std::uint16_t>(segment);
            command.minute = static_cast<std::uint16_t>(minute);
            PrivSubmit(aRequestId, aClientId, command);
        }
    }

    void FurnaceMessageHandler::PrivHandleStopCommand(uint32_t aRequestId, uint32_t aClientId)
    {
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "StopCommand received");
        PrivSubmit(aRequestId, aClientId, Control::CommandId::Stop);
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
            PrivSendAck(aRequestId, aClientId, false, "Program not found, or not valid");
            return;
        }

        Control::Command command;
        command.id = Control::CommandId::Load;
        PrivSubmit(aRequestId, aClientId, command, &profile);
    }

    void FurnaceMessageHandler::PrivHandleUnloadCommand(uint32_t aRequestId, uint32_t aClientId)
    {
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "UnloadCommand received");
        PrivSubmit(aRequestId, aClientId, Control::CommandId::Clear);
    }

    void FurnaceMessageHandler::PrivHandleSetTempCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetTempCommand* aCmd)
    {
        if (aCmd == nullptr)
        {
            PrivSendAck(aRequestId, aClientId, false, "Invalid SetTempCommand");
            return;
        }

        const float temp = aCmd->temperature();
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "SetTempCommand received: {} C", temp);

        Control::Command command;
        command.id = Control::CommandId::SetTemp;
        command.targetTemp = temp;
        PrivSubmit(aRequestId, aClientId, command);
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
            PrivSubmit(aRequestId, aClientId, Control::CommandId::Off);
            break;
        case ::Furnace::FurnaceMode::Profile:
            PrivSubmit(aRequestId, aClientId, Control::CommandId::SelectProfile);
            break;
        case ::Furnace::FurnaceMode::Manual:
            PrivSubmit(aRequestId, aClientId, Control::CommandId::SelectManual);
            break;
        case ::Furnace::FurnaceMode::Fault:
        default:
            PrivSendAck(aRequestId, aClientId, false, "Fault mode can't be selected");
            break;
        }
    }

    void FurnaceMessageHandler::PrivHandleSetTimeScaleCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetTimeScaleCommand* aCmd)
    {
        if ((mySimulator == nullptr) || (aCmd == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Only available in the simulator");
        }
        else
        {
            mySimulator->SetTimeScale(aCmd->time_scale());
            PrivSendAck(aRequestId, aClientId, true);
        }
    }

    void FurnaceMessageHandler::PrivHandleCalibrateCurrentCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::CalibrateCurrentCommand* aCmd)
    {
        if (aCmd == nullptr)
        {
            PrivSendAck(aRequestId, aClientId, false, "Missing current");
        }
        else
        {
            const float current = aCmd->current();
            myLogger.Log(Log::LogLevel::Info, "MsgHandler", "CalibrateCurrentCommand received: {:.1f} A", current);
            Control::Command command;
            command.id = Control::CommandId::CalibrateCurrent;
            command.current = current;
            PrivSubmit(aRequestId, aClientId, command);
        }
    }

    void FurnaceMessageHandler::PrivHandleSetSimulatedFaultCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetSimulatedFaultCommand* aCmd)
    {
        if ((mySimulator == nullptr) || (aCmd == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Only available in the simulator");
        }
        else
        {
            mySimulator->SetFault(aCmd->fault(), aCmd->active());
            PrivSendAck(aRequestId, aClientId, true);
        }
    }

    void FurnaceMessageHandler::PrivHandlePressButtonCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::PressButtonCommand* aCmd)
    {
        if ((mySimulator == nullptr) || (aCmd == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Only available in the simulator");
        }
        else
        {
            mySimulator->PressButton(aCmd->button() == ::Furnace::FurnaceButton::On);
            PrivSendAck(aRequestId, aClientId, true);
        }
    }

    void FurnaceMessageHandler::PrivHandleHistoryRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::HistoryRequest*)
    {
        // TODO: Implement history retrieval
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "HistoryRequest - not implemented");
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "History not implemented");
    }

    void FurnaceMessageHandler::PrivHandleListProgramsRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "ListProgramsRequest received");
        myProfileLoader.ListPrograms(myPrograms);
        const auto size = MessageCodec::EncodeProgramListResponse(aRequestId, myPrograms, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), size);
        }
        else
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::ServerError, "The program list is too large");
        }
    }

    void FurnaceMessageHandler::PrivHandleGetProgramRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::GetProgramRequest* aReq)
    {
        if ((aReq == nullptr) || (aReq->name() == nullptr))
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::BadRequest, "Missing program name");
            return;
        }

        const char* name = aReq->name()->c_str();
        myLogger.Log(Log::LogLevel::Debug, "MsgHandler", "GetProgramRequest received for: {}", name);

        if (!myProfileLoader.ReadProgram(name, myProgramContent))
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::NotFound, "Program not found, or too large");
            return;
        }

        const auto size = MessageCodec::EncodeProgramContentResponse(aRequestId, name, myProgramContent, myEncodeBuffer);
        if (size > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), size);
        }
        else
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::ServerError, "The program is too large");
        }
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
        PrivSendError(aRequestId, aClientId, ErrorCode::NotImplemented, "SavePreferences not implemented");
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

    void FurnaceMessageHandler::PrivSubmit(uint32_t aRequestId, uint32_t aClientId, Control::Command aCommand, const Furnace::Profile* aProfile)
    {
        bool isSubmitted = false;
        const auto free = etl::find_if(myWaiting.begin(), myWaiting.end(), [](const Waiting& aWaiting) { return !aWaiting.isUsed; });

        if (free != myWaiting.end())
        {
            const auto ticket = static_cast<uint32_t>(etl::distance(myWaiting.begin(), free));
            aCommand.ticket = ticket;
            isSubmitted = (aProfile != nullptr) ? myMailbox.SubmitLoad(ticket, *aProfile) : myMailbox.Submit(aCommand);
            free->requestId = aRequestId;
            free->clientId = aClientId;
            free->isUsed = isSubmitted;
        }

        if (!isSubmitted)
        {
            PrivSendAck(aRequestId, aClientId, false, "Too many commands are waiting; try again");
        }
    }

    void FurnaceMessageHandler::PrivSubmit(uint32_t aRequestId, uint32_t aClientId, Control::CommandId anId)
    {
        Control::Command command;
        command.id = anId;
        PrivSubmit(aRequestId, aClientId, command);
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
