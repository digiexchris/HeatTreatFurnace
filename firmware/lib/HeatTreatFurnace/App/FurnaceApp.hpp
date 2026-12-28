#ifndef HEATTREATFURNACE_APP_FURNACE_APP_HPP
#define HEATTREATFURNACE_APP_FURNACE_APP_HPP

#include "Communication/FurnaceMessageHandler.hpp"
#include "Control/ControlLoop.hpp"
#include "Panel/FrontPanel.hpp"
#include "Storage/ElementStore.hpp"
#include "Storage/RunRecorder.hpp"
#include "Storage/SafetyRecorder.hpp"
#include "Storage/SafetyStorage.hpp"

namespace HeatTreatFurnace::App
{
    /**
     * @brief Everything outside the control task: messages, storage, logs, and history
     *
     * Shared by the simulator and the ESP32. To start up:
     * 1. Call Load
     * 2. Create the ControlLoop with GetMailbox and GetControlSettings
     * 3. Call Restore, before the first control cycle
     * 4. Call Update regularly from the network task, at least every second
     */
    class FurnaceApp : public Communication::IStateProvider
    {
    public:
        struct Platform
        {
            Storage::IFileStore& files;
            Storage::HistoryBuffer& history; ///< Its size sets how much is kept
            Control::Millis historyInterval;
            Communication::ITransport& transport;
            Communication::ISystemInfo& systemInfo;
            Log::LogService& logger;
            Communication::ISimulatorControls* simulator; ///< Null on the real furnace
        };

        explicit FurnaceApp(const Platform& aPlatform);

        void Load();
        void Restore(Control::ControlLoop& aLoop);

        /// Pass the time since startup
        void Update(Control::Millis anUptime);

        /// Call whenever the time arrives from the internet, in milliseconds since 1970. Everything works without it
        void SetInternetTime(std::int64_t aTimeMs);

        /// Write everything that's waiting. Call before a planned restart
        void Flush();

        /// Stop heating, for callers that aren't connected to the message handler. Returns false if the queue is full
        [[nodiscard]] bool Stop();

        /// Why a firmware update isn't allowed now, or empty if it is
        [[nodiscard]] etl::string_view GetUpdateRefusal() const;

        [[nodiscard]] Control::Mailbox& GetMailbox() &;
        [[nodiscard]] Control::ControlSettings GetControlSettings() const;
        [[nodiscard]] Communication::FurnaceMessageHandler& GetMessageHandler() &;

        /// Pass it the operator's events and the real time, on the same task as Update
        [[nodiscard]] Panel::FrontPanel& GetPanel() &;

        [[nodiscard]] Communication::FurnaceStateData GetCurrentState() const override;

    private:
        void PrivPassReplies();
        void PrivApplyPreferences();
        void PrivUpdateTempChange(const Control::Snapshot& aSnapshot);

        Control::Mailbox myMailbox;
        Communication::ISimulatorControls* mySimulator;
        Log::LogService& myLogger;
        Communication::ISystemInfo& mySystemInfo;
        Storage::FurnaceClock myClock;
        Storage::LastRunStore myLastRuns;
        Storage::ProfileStore myProfiles;
        Settings::PreferencesStore myPreferences;
        Storage::LogStore myLogs;
        Storage::HistoryStore myHistory;
        Storage::SafetyStorage mySafetyStorage;
        Storage::SafetyRecorder mySafetyRecorder;
        Storage::RunRecorder myRunRecorder;
        Storage::ElementStore myElements;
        Communication::FurnaceMessageHandler myMessageHandler;
        Panel::FrontPanel myPanel;
        Storage::SavedRun mySavedRun;
        std::uint32_t myClockChange = 0U;
        Control::Millis myRateTime{0};
        float myRateTemp = 0.0F;
        float myTempChange = 0.0F; ///< °C per hour
        bool myHasRateTemp = false;
    };
}

#endif // HEATTREATFURNACE_APP_FURNACE_APP_HPP
