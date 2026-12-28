#include "FurnaceMessageHandler.hpp"

#include "Communication/Messages.hpp"
#include "Control/CurrentMeter.hpp"
#include "Storage/CalibrationText.hpp"
#include "Storage/ProfileText.hpp"

#include <etl/algorithm.h>
#include <etl/iterator.h>

namespace HeatTreatFurnace::Communication
{
    FurnaceMessageHandler::FurnaceMessageHandler(
        Control::Mailbox& aMailbox,
        ITransport& aTransport,
        IStateProvider& aStateProvider,
        const Stores& someStores,
        Log::LogService& aLogger,
        ISimulatorControls* aSimulator)
        : IMessageHandler()
          , myMailbox(aMailbox)
          , myTransport(aTransport)
          , myStateProvider(aStateProvider)
          , myStores(someStores)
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
            PrivHandleStartCommand(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::JumpCommand:
            PrivHandleJumpCommand(requestId, aClientId, envelope->message_as_JumpCommand());
            break;

        case ::Furnace::ClientMessage::SetLidCommand:
            PrivHandleSetLidCommand(requestId, aClientId, envelope->message_as_SetLidCommand());
            break;

        case ::Furnace::ClientMessage::SetSimulatedConditionCommand:
            PrivHandleSetSimulatedConditionCommand(requestId, aClientId, envelope->message_as_SetSimulatedConditionCommand());
            break;

        case ::Furnace::ClientMessage::SetInternetCommand:
            PrivHandleSetInternetCommand(requestId, aClientId, envelope->message_as_SetInternetCommand());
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

        case ::Furnace::ClientMessage::LearnCurrentCommand:
            myLogger.Log(Log::LogLevel::Info, "MsgHandler", "LearnCurrentCommand received");
            PrivSubmit(requestId, aClientId, Control::CommandId::LearnCurrent);
            break;

        case ::Furnace::ClientMessage::SetClockCommand:
            if (envelope->message_as_SetClockCommand() != nullptr)
            {
                myStores.clock.SetTime(envelope->message_as_SetClockCommand()->time_ms(), Storage::TimeSource::Browser);
            }
            PrivSendAck(requestId, aClientId, true);
            break;

        case ::Furnace::ClientMessage::DismissDriftCommand:
            myStores.elements.Dismiss();
            PrivSendAck(requestId, aClientId, true);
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

        case ::Furnace::ClientMessage::ListProfilesRequest:
            PrivHandleListProfilesRequest(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::GetProfileRequest:
            PrivHandleGetProfileRequest(requestId, aClientId, envelope->message_as_GetProfileRequest());
            break;

        case ::Furnace::ClientMessage::SaveProfileRequest:
            PrivHandleSaveProfileRequest(requestId, aClientId, envelope->message_as_SaveProfileRequest());
            break;

        case ::Furnace::ClientMessage::DeleteProfileRequest:
            PrivHandleDeleteProfileRequest(requestId, aClientId, envelope->message_as_DeleteProfileRequest());
            break;

        case ::Furnace::ClientMessage::GetPreferencesRequest:
            PrivHandleGetPreferencesRequest(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::SavePreferencesRequest:
            PrivHandleSavePreferencesRequest(requestId, aClientId, envelope->message_as_SavePreferencesRequest());
            break;

        case ::Furnace::ClientMessage::GetBackupRequest:
            PrivHandleGetBackupRequest(requestId, aClientId);
            break;

        case ::Furnace::ClientMessage::RestoreBackupRequest:
            PrivHandleRestoreBackupRequest(requestId, aClientId, envelope->message_as_RestoreBackupRequest());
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
            SendReply(reply);
        }
    }

    void FurnaceMessageHandler::SendReply(const Control::Reply& aReply)
    {
        const auto index = static_cast<std::size_t>(aReply.ticket);
        if (index < myWaiting.size())
        {
            Waiting& waiting = myWaiting.at(index);
            const bool isAccepted = aReply.result == Control::Result::Accepted;
            waiting.isUsed = false;
            if (waiting.isPreferences && isAccepted)
            {
                PrivSavePreferences(waiting.requestId, waiting.clientId);
            }
            else if (isAccepted)
            {
                PrivSendAck(waiting.requestId, waiting.clientId, true, nullptr);
            }
            else
            {
                PrivRefuse(waiting.requestId, waiting.clientId, aReply, waiting.command);
            }
            myArePreferencesWaiting = myArePreferencesWaiting && (!waiting.isPreferences);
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

    void FurnaceMessageHandler::PrivHandleStartCommand(uint32_t aRequestId, uint32_t aClientId)
    {
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "StartCommand received");
        PrivSubmit(aRequestId, aClientId, Control::CommandId::Start);
    }

    void FurnaceMessageHandler::PrivHandleJumpCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::JumpCommand* aCmd)
    {
        if (aCmd == nullptr)
        {
            PrivSendAck(aRequestId, aClientId, false, "Invalid JumpCommand");
        }
        else
        {
            myLogger.Log(Log::LogLevel::Info, "MsgHandler", "JumpCommand received: {} s", aCmd->seconds());
            Control::Command command;
            command.id = Control::CommandId::Jump;
            command.seconds = aCmd->seconds();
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
        if ((aCmd == nullptr) || (aCmd->profile() == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Missing profile name");
            return;
        }

        const char* profileName = aCmd->profile()->c_str();
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "LoadCommand received for: {}", profileName);

        Storage::ErrorText error;
        const Control::ControlConfig config = myStores.preferences.Get().GetControlSettings().config;
        bool isValid = myStores.profiles.Load(profileName, myProfile, error);
        if (isValid)
        {
            isValid = Storage::CheckLimits(myProfile, config.minTargetTemp, config.maxTargetTemp, error);
        }
        if (!isValid)
        {
            PrivSendAck(aRequestId, aClientId, false, error.c_str());
            return;
        }

        Control::Command command;
        command.id = Control::CommandId::Load;
        PrivSubmit(aRequestId, aClientId, command, &myProfile);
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

    void FurnaceMessageHandler::PrivHandleSetLidCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetLidCommand* aCmd)
    {
        if ((mySimulator == nullptr) || (aCmd == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Only available in the simulator");
        }
        else
        {
            mySimulator->SetLid(aCmd->open());
            PrivSendAck(aRequestId, aClientId, true);
        }
    }

    void FurnaceMessageHandler::PrivHandleSetSimulatedConditionCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetSimulatedConditionCommand* aCmd)
    {
        if ((mySimulator == nullptr) || (aCmd == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Only available in the simulator");
        }
        else
        {
            mySimulator->SetCondition(aCmd->condition(), aCmd->value());
            PrivSendAck(aRequestId, aClientId, true);
        }
    }

    void FurnaceMessageHandler::PrivHandleSetInternetCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetInternetCommand* aCmd)
    {
        if ((mySimulator == nullptr) || (aCmd == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Only available in the simulator");
        }
        else
        {
            mySimulator->SetInternet(aCmd->connected());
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

    void FurnaceMessageHandler::PrivHandleHistoryRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::HistoryRequest* aReq)
    {
        const uint32_t since = (aReq != nullptr) ? aReq->after_s() : 0U;
        const int32_t limit = (aReq != nullptr) ? aReq->limit() : 0;
        const bool hasMore = myStores.history.Read(since, (limit > 0) ? static_cast<size_t>(limit) : 0U, myPage);
        PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodeHistoryResponse(aRequestId, myStores.history, myStores.clock.GetStartups(), myPage, hasMore, myEncodeBuffer));
    }

    void FurnaceMessageHandler::PrivHandleListProfilesRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        myStores.profiles.List(myProfiles);
        const float voltage = myStores.preferences.Get().GetNumber("Supply_Voltage");
        PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodeProfileListResponse(aRequestId, myProfiles, voltage, myEncodeBuffer));
    }

    void FurnaceMessageHandler::PrivHandleGetProfileRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::GetProfileRequest* aReq)
    {
        if ((aReq == nullptr) || (aReq->name() == nullptr))
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::BadRequest, "Missing profile name");
        }
        else if (!myStores.profiles.Read(aReq->name()->c_str(), myText))
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::NotFound, "Profile not found, or too large");
        }
        else
        {
            PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodeProfileContentResponse(aRequestId, aReq->name()->c_str(), myText, myEncodeBuffer));
        }
    }

    void FurnaceMessageHandler::PrivHandleSaveProfileRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SaveProfileRequest* aReq)
    {
        if ((aReq == nullptr) || (aReq->name() == nullptr) || (aReq->content() == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Missing profile name or content");
        }
        else
        {
            Storage::ErrorText error;
            const etl::string_view content(aReq->content()->c_str(), static_cast<std::size_t>(aReq->content()->size()));
            const bool isSaved = myStores.profiles.Save(aReq->name()->c_str(), content, error);
            myLogger.Log(Log::LogLevel::Info, "MsgHandler", "Save profile {}: {}", aReq->name()->c_str(), isSaved ? "saved" : error.c_str());
            PrivSendAck(aRequestId, aClientId, isSaved, error.c_str());
        }
    }

    void FurnaceMessageHandler::PrivHandleDeleteProfileRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::DeleteProfileRequest* aReq)
    {
        if ((aReq == nullptr) || (aReq->name() == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Missing profile name");
        }
        else
        {
            Storage::ErrorText error;
            const bool isRemoved = myStores.profiles.Remove(aReq->name()->c_str(), error);
            myLogger.Log(Log::LogLevel::Info, "MsgHandler", "Delete profile {}: {}", aReq->name()->c_str(), isRemoved ? "deleted" : error.c_str());
            PrivSendAck(aRequestId, aClientId, isRemoved, error.c_str());
        }
    }

    void FurnaceMessageHandler::PrivHandleGetPreferencesRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        myStores.preferences.Get().WriteJson(myText);
        PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodePreferencesResponse(aRequestId, myText.c_str(), myEncodeBuffer));
    }

    void FurnaceMessageHandler::PrivHandleSavePreferencesRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SavePreferencesRequest* aReq)
    {
        Settings::Preferences::ErrorText error;

        if ((aReq == nullptr) || (aReq->json() == nullptr))
        {
            PrivSendAck(aRequestId, aClientId, false, "Missing preferences");
        }
        else if (myArePreferencesWaiting)
        {
            PrivSendAck(aRequestId, aClientId, false, "Other preferences are being saved; try again");
        }
        else
        {
            myRestored.reset();
            myNewPreferences = myStores.preferences.Get();
            const etl::string_view json(aReq->json()->c_str(), static_cast<std::size_t>(aReq->json()->size()));
            if (!myNewPreferences.ReadJson(json, error))
            {
                PrivSendAck(aRequestId, aClientId, false, error.c_str());
            }
            else if (myNewPreferences.HasSameControlSettings(myStores.preferences.Get()))
            {
                PrivSavePreferences(aRequestId, aClientId);
            }
            else
            {
                // Saved once the control loop accepts them, which it only does while nothing is heating
                Control::Command command;
                command.id = Control::CommandId::Configure;
                PrivSubmit(aRequestId, aClientId, command);
            }
        }
    }

    void FurnaceMessageHandler::PrivSavePreferences(uint32_t aRequestId, uint32_t aClientId)
    {
        const bool isSaved = myStores.preferences.Save(myNewPreferences);
        myLogger.Log(Log::LogLevel::Info, "MsgHandler", "Preferences changed");
        PrivSendAck(aRequestId, aClientId, isSaved, "The preferences are in use, but couldn't be saved for the next restart");
    }

    void FurnaceMessageHandler::PrivHandleGetBackupRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        Storage::WriteCalibration(myMailbox.GetSnapshot().calibration, myText);
        PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodeBackupResponse(aRequestId, etl::string_view(myText), myStores.elements.Write(),
                                                                                  myStores.lastRuns.Write(), myEncodeBuffer));
    }

    void FurnaceMessageHandler::PrivHandleRestoreBackupRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::RestoreBackupRequest* aReq)
    {
        Settings::Preferences::ErrorText error;
        const Control::CommandSet allowed = myMailbox.GetSnapshot().allowed;

        if (aReq == nullptr)
        {
            PrivSendAck(aRequestId, aClientId, false, "Missing backup");
        }
        else if (myArePreferencesWaiting)
        {
            PrivSendAck(aRequestId, aClientId, false, "Other preferences are being saved; try again");
        }
        else if ((allowed & Control::ToBit(Control::CommandId::Configure)) == 0U)
        {
            Control::Reply reply;
            reply.result = Control::Result::NotAllowedNow;
            PrivRefuse(aRequestId, aClientId, reply, Control::CommandId::Configure);
        }
        else if (!PrivReadBackup(*aReq, error))
        {
            PrivSendAck(aRequestId, aClientId, false, error.c_str());
        }
        else if (aReq->check_only())
        {
            PrivSendAck(aRequestId, aClientId, true);
        }
        else
        {
            myLogger.Log(Log::LogLevel::Info, "MsgHandler", "Restoring a backup");
            myStores.lastRuns.Restore(etl::string_view(aReq->last_runs()->c_str(), static_cast<std::size_t>(aReq->last_runs()->size())));
            PrivSubmit(aRequestId, aClientId, Control::CommandId::Configure);
        }
    }

    bool FurnaceMessageHandler::PrivReadBackup(const ::Furnace::RestoreBackupRequest& aReq, Settings::Preferences::ErrorText& anError)
    {
        bool isRead = false;
        if ((aReq.preferences() == nullptr) || (aReq.calibration() == nullptr) || (aReq.elements() == nullptr) || (aReq.last_runs() == nullptr))
        {
            anError = "Part of the backup is missing";
        }
        else
        {
            const etl::string_view json(aReq.preferences()->c_str(), static_cast<std::size_t>(aReq.preferences()->size()));
            const etl::string_view calibration(aReq.calibration()->c_str(), static_cast<std::size_t>(aReq.calibration()->size()));
            const etl::string_view elements(aReq.elements()->c_str(), static_cast<std::size_t>(aReq.elements()->size()));
            const etl::string_view lastRuns(aReq.last_runs()->c_str(), static_cast<std::size_t>(aReq.last_runs()->size()));

            Control::Measurements measurements;
            const bool isCalibrationRead = Storage::ReadCalibration(calibration, measurements.calibration);
            const bool areElementsRead = Storage::ElementStore::Read(elements, measurements.bands);
            const bool areRunsValid = Storage::LastRunStore::IsValid(lastRuns);
            const bool isCalibrationValid = Control::CurrentMeter::IsValid(measurements.calibration, Control::ControlConfig{});

            if ((!isCalibrationRead) || (!areElementsRead) || (!areRunsValid) || (!isCalibrationValid))
            {
                anError = "The measurements in the backup are damaged";
            }
            else
            {
                // Its error says why
                myNewPreferences = myStores.preferences.Get();
                isRead = myNewPreferences.ReadJson(json, anError);
                myRestored = measurements;
            }
        }
        return isRead;
    }

    void FurnaceMessageHandler::PrivHandleGetDebugInfoRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        myText.clear();
        myStores.systemInfo.WriteJson(myText);
        PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodeDebugInfoResponse(aRequestId, myText.c_str(), myEncodeBuffer));
    }

    void FurnaceMessageHandler::PrivHandleListLogsRequest(uint32_t aRequestId, uint32_t aClientId)
    {
        myStores.logs.UpdateList();
        PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodeLogListResponse(aRequestId, myStores.logs, myStores.clock, myEncodeBuffer));
    }

    void FurnaceMessageHandler::PrivHandleGetLogRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::GetLogRequest* aReq)
    {
        if ((aReq == nullptr) || (aReq->name() == nullptr))
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::BadRequest, "Missing log name");
        }
        else
        {
            const char* name = aReq->name()->c_str();
            const uint32_t offset = aReq->offset();
            const std::optional<uint32_t> size = myStores.logs.GetSize(name);
            bool isRead = false;
            if (size.has_value() && (offset <= *size))
            {
                isRead = myStores.logs.Read(name, offset, myText);
            }
            if (isRead)
            {
                PrivSendEncoded(aRequestId, aClientId, MessageCodec::EncodeLogContentResponse(aRequestId, name, myStores.clock.GetStartups(), myText, offset, size.value_or(0U), myEncodeBuffer));
            }
            else
            {
                PrivSendError(aRequestId, aClientId, ErrorCode::NotFound, "Log not found");
            }
        }
    }

    void FurnaceMessageHandler::PrivSendEncoded(uint32_t aRequestId, uint32_t aClientId, size_t aSize)
    {
        if (aSize > 0U)
        {
            myTransport.Send(aClientId, myEncodeBuffer.data(), aSize);
        }
        else
        {
            PrivSendError(aRequestId, aClientId, ErrorCode::ServerError, "The answer is too large to send");
        }
    }

    void FurnaceMessageHandler::PrivSubmit(uint32_t aRequestId, uint32_t aClientId, Control::Command aCommand, const Furnace::Profile* aProfile)
    {
        bool isSubmitted = false;
        const auto free = etl::find_if(myWaiting.begin(), myWaiting.end(), [](const Waiting& aWaiting) { return !aWaiting.isUsed; });

        if (free != myWaiting.end())
        {
            const auto ticket = static_cast<uint32_t>(etl::distance(myWaiting.begin(), free));
            aCommand.ticket = ticket;
            const bool isPreferences = aCommand.id == Control::CommandId::Configure;
            if (isPreferences)
            {
                isSubmitted = myMailbox.SubmitSettings(ticket, myNewPreferences.GetControlSettings(), myRestored);
                myArePreferencesWaiting = isSubmitted;
            }
            else
            {
                isSubmitted = (aProfile != nullptr) ? myMailbox.SubmitLoad(ticket, *aProfile) : myMailbox.Submit(aCommand);
            }
            free->isPreferences = isPreferences;
            free->command = aCommand.id;
            free->requestId = aRequestId;
            free->clientId = aClientId;
            free->isUsed = isSubmitted;
        }

        if (!isSubmitted)
        {
            PrivSendAck(aRequestId, aClientId, false, "Too many commands are waiting. Try again.");
        }
    }

    void FurnaceMessageHandler::PrivSubmit(uint32_t aRequestId, uint32_t aClientId, Control::CommandId anId)
    {
        Control::Command command;
        command.id = anId;
        PrivSubmit(aRequestId, aClientId, command);
    }

    void FurnaceMessageHandler::PrivRefuse(uint32_t aRequestId, uint32_t aClientId, const Control::Reply& aReply, Control::CommandId aCommand)
    {
        const Control::Snapshot snapshot = myMailbox.GetSnapshot();
        const Settings::Preferences& preferences = myStores.preferences.Get();
        const Control::ControlConfig config = preferences.GetControlSettings().config;
        etl::string<160> text;
        AppendRefusal(text, aReply, aCommand, RefusalContext{snapshot, config.minTargetTemp, config.maxTargetTemp, preferences.GetEquipment()});
        PrivSendAck(aRequestId, aClientId, false, text.c_str());
    }

    void FurnaceMessageHandler::PrivSendAck(uint32_t aRequestId, uint32_t aClientId, bool aSuccess, const char* aError)
    {
        auto size = MessageCodec::EncodeAck(aRequestId, aSuccess, aSuccess ? nullptr : aError, myEncodeBuffer);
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
