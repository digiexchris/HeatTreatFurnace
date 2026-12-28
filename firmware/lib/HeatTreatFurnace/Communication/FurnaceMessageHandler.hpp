#ifndef HEATTREATFURNACE_COMMUNICATION_FURNACE_MESSAGE_HANDLER_HPP
#define HEATTREATFURNACE_COMMUNICATION_FURNACE_MESSAGE_HANDLER_HPP

#include "IMessageHandler.hpp"
#include "ITransport.hpp"
#include "IStateProvider.hpp"
#include "ISimulatorControls.hpp"
#include "ISystemInfo.hpp"
#include "MessageCodec.hpp"
#include "Control/Mailbox.hpp"
#include "Log/LogService.hpp"
#include "Settings/PreferencesStore.hpp"
#include "Storage/ElementStore.hpp"
#include "Storage/FurnaceClock.hpp"
#include "Storage/HistoryStore.hpp"
#include "Storage/LogStore.hpp"
#include "Storage/ProfileStore.hpp"

#include <etl/array.h>

namespace HeatTreatFurnace::Communication
{
    namespace ErrorCode
    {
        constexpr int32_t BadRequest = 400;
        constexpr int32_t NotFound = 404;
        constexpr int32_t ServerError = 500;
    }

    /// Everything the browser can read or change, apart from control
    struct Stores
    {
        Storage::ProfileStore& profiles;
        Settings::PreferencesStore& preferences;
        Storage::LogStore& logs;
        Storage::HistoryStore& history;
        Storage::ElementStore& elements;
        Storage::FurnaceClock& clock;
        ISystemInfo& systemInfo;
        Storage::LastRunStore& lastRuns;
    };

    /**
     * @brief Message handler that passes FlatBuffers commands to the control loop
     *
     * Commands are acknowledged once the control loop accepts or refuses them, so call SendReplies regularly.
     */
    class FurnaceMessageHandler : public IMessageHandler
    {
    public:
        /// For commands from elsewhere, whose replies aren't sent to a client
        static constexpr std::uint32_t NO_TICKET = 0xFFFFFFFFU;

        FurnaceMessageHandler(
            Control::Mailbox& aMailbox,
            ITransport& aTransport,
            IStateProvider& aStateProvider,
            const Stores& someStores,
            Log::LogService& aLogger,
            ISimulatorControls* aSimulator = nullptr);

        void HandleMessage(uint32_t aClientId, const uint8_t* aData, size_t aLen) override;

        /// Acknowledge the commands that the control loop has answered
        void SendReplies();
        /// The same for one answer. Does nothing if the command came from elsewhere
        void SendReply(const Control::Reply& aReply);

        /**
         * @brief Broadcast current state to all clients
         *
         * Call this periodically or when state changes to update clients.
         */
        void BroadcastState();

    private:
        void PrivHandleStartCommand(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleJumpCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::JumpCommand* aCmd);
        void PrivHandleSetLidCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetLidCommand* aCmd);
        void PrivHandleSetInternetCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetInternetCommand* aCmd);
        void PrivHandleStopCommand(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleLoadCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::LoadCommand* aCmd);
        void PrivHandleUnloadCommand(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleSetTempCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetTempCommand* aCmd);
        void PrivHandleSetModeCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetModeCommand* aCmd);
        void PrivHandleCalibrateCurrentCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::CalibrateCurrentCommand* aCmd);
        void PrivHandleSetSimulatedFaultCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetSimulatedFaultCommand* aCmd);
        void PrivHandleSetSimulatedConditionCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetSimulatedConditionCommand* aCmd);
        void PrivHandlePressButtonCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::PressButtonCommand* aCmd);
        void PrivHandleSetTimeScaleCommand(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SetTimeScaleCommand* aCmd);

        void PrivHandleHistoryRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::HistoryRequest* aReq);
        void PrivHandleListProfilesRequest(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleGetProfileRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::GetProfileRequest* aReq);
        void PrivHandleSaveProfileRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SaveProfileRequest* aReq);
        void PrivHandleDeleteProfileRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::DeleteProfileRequest* aReq);
        void PrivHandleGetPreferencesRequest(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleSavePreferencesRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::SavePreferencesRequest* aReq);
        void PrivHandleGetBackupRequest(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleRestoreBackupRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::RestoreBackupRequest* aReq);
        /// Fills in myNewPreferences and myRestored. On failure, the error says why
        [[nodiscard]] bool PrivReadBackup(const ::Furnace::RestoreBackupRequest& aReq, Settings::Preferences::ErrorText& anError);
        void PrivHandleGetDebugInfoRequest(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleListLogsRequest(uint32_t aRequestId, uint32_t aClientId);
        void PrivHandleGetLogRequest(uint32_t aRequestId, uint32_t aClientId, const ::Furnace::GetLogRequest* aReq);

        /// Submit a command, with a profile if it's Load. The acknowledgement follows from SendReplies
        void PrivSubmit(uint32_t aRequestId, uint32_t aClientId, Control::Command aCommand, const Furnace::Profile* aProfile = nullptr);
        void PrivSubmit(uint32_t aRequestId, uint32_t aClientId, Control::CommandId anId);
        /// Save the preferences that are waiting, and acknowledge
        void PrivSavePreferences(uint32_t aRequestId, uint32_t aClientId);
        /// Send the encoded message, or an error if it didn't fit
        void PrivSendEncoded(uint32_t aRequestId, uint32_t aClientId, size_t aSize);
        void PrivSendAck(uint32_t aRequestId, uint32_t aClientId, bool aSuccess, const char* aError = nullptr);
        void PrivSendError(uint32_t aRequestId, uint32_t aClientId, int32_t aCode, const char* aMessage);

        /// A command waiting for its answer. Its position in the table is the ticket
        void PrivRefuse(uint32_t aRequestId, uint32_t aClientId, const Control::Reply& aReply, Control::CommandId aCommand);

        struct Waiting
        {
            uint32_t requestId = 0U;
            uint32_t clientId = 0U;
            bool isUsed = false;
            bool isPreferences = false;
            Control::CommandId command = Control::CommandId::None;
        };

        Control::Mailbox& myMailbox;
        ITransport& myTransport;
        IStateProvider& myStateProvider;
        Stores myStores;
        Log::LogService& myLogger;
        ISimulatorControls* mySimulator;
        etl::array<Waiting, Control::Mailbox::MAX_COMMANDS> myWaiting;
        etl::vector<uint8_t, MAX_MESSAGE_SIZE> myEncodeBuffer;
        // Too large for a task's stack
        Storage::ProfileList myProfiles;
        Storage::ProfileContent myText;
        Storage::HistoryPage myPage;
        Furnace::Profile myProfile;
        Settings::Preferences myNewPreferences;
        std::optional<Control::Measurements> myRestored; ///< To send with the new preferences
        bool myArePreferencesWaiting = false; ///< For the control loop to accept them
    };
} // namespace HeatTreatFurnace::Communication

#endif // HEATTREATFURNACE_COMMUNICATION_FURNACE_MESSAGE_HANDLER_HPP
