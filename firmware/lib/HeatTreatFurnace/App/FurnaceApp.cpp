#include "App/FurnaceApp.hpp"

#include "Communication/SnapshotConverter.hpp"

#include <cmath>

namespace HeatTreatFurnace::App
{
    FurnaceApp::FurnaceApp(const Platform& aPlatform)
        : Communication::IStateProvider(),
          mySimulator(aPlatform.simulator),
          myLogger(aPlatform.logger),
          myProfiles(aPlatform.files),
          myPreferences(aPlatform.files, aPlatform.logger),
          myLogs(aPlatform.files, aPlatform.logger),
          myHistory(aPlatform.files, aPlatform.history, aPlatform.historyInterval, aPlatform.logger),
          mySafetyStorage(aPlatform.files),
          mySafetyRecorder(mySafetyStorage, aPlatform.logger),
          myRunRecorder(aPlatform.files, myLogs, myMailbox, aPlatform.logger),
          myMessageHandler(myMailbox, aPlatform.transport, *this,
                           Communication::Stores{myProfiles, myPreferences, myLogs, myHistory, aPlatform.systemInfo},
                           aPlatform.logger, aPlatform.simulator)
    {
    }

    void FurnaceApp::Load()
    {
        myPreferences.Load();
        PrivApplyPreferences();
        myHistory.Load();
    }

    void FurnaceApp::Restore(Control::ControlLoop& aLoop)
    {
        aLoop.Restore(mySafetyRecorder.Load());
        myRunRecorder.Load(mySavedRun);
        if (!mySavedRun.profile.segments.empty())
        {
            // If it's refused, the recorder sees that nothing is loaded and deletes what was saved
            const bool isRestored = aLoop.RestoreRun(mySavedRun.profile, mySavedRun.place);
            myLogger.Log(isRestored ? Log::LogLevel::Info : Log::LogLevel::Error, "Storage",
                         isRestored ? "Restored the loaded profile" : "The saved profile doesn't fit the current limits, so it isn't loaded");
        }
    }

    void FurnaceApp::Update(std::int64_t aTimeMs)
    {
        const Control::Snapshot snapshot = myMailbox.GetSnapshot();
        myTimeMs = aTimeMs;

        // Before anything slower, so a fault is saved as soon as possible
        mySafetyRecorder.Update(snapshot, aTimeMs);
        myMessageHandler.SendReplies();
        PrivApplyPreferences();
        myRunRecorder.Update(snapshot, aTimeMs);
        myHistory.Update(snapshot, aTimeMs);
        PrivUpdateTempChange(snapshot);
    }

    void FurnaceApp::Flush()
    {
        myRunRecorder.Flush(myMailbox.GetSnapshot(), myTimeMs);
        myHistory.Flush();
    }

    bool FurnaceApp::Stop()
    {
        Control::Command command;
        command.id = Control::CommandId::Stop;
        command.ticket = Communication::FurnaceMessageHandler::NO_TICKET;
        return myMailbox.Submit(command);
    }

    etl::string_view FurnaceApp::GetUpdateRefusal() const
    {
        return (myMailbox.GetSnapshot().state == Control::State::Off) ? etl::string_view() : etl::string_view("Set the mode to Off before updating the firmware");
    }

    Control::Mailbox& FurnaceApp::GetMailbox() &
    {
        return myMailbox;
    }

    Control::ControlSettings FurnaceApp::GetControlSettings() const
    {
        return myPreferences.Get().GetControlSettings();
    }

    Communication::FurnaceMessageHandler& FurnaceApp::GetMessageHandler() &
    {
        return myMessageHandler;
    }

    std::int64_t FurnaceApp::GetLatestTimeMs() const
    {
        return myHistory.GetLatestTimeMs();
    }

    Communication::FurnaceStateData FurnaceApp::GetCurrentState() const
    {
        const Control::Snapshot snapshot = myMailbox.GetSnapshot();
        const std::optional<float> restoredTemp = myRunRecorder.GetRestoredTemp();
        Communication::FurnaceStateData state;

        Communication::FillState(snapshot, myTimeMs, state);
        state.tempChange = myTempChange;
        state.energy = myRunRecorder.GetEnergy(snapshot);
        state.isRestored = restoredTemp.has_value();
        state.restoredKilnTemp = restoredTemp.value_or(0.0F);
        if (mySimulator != nullptr)
        {
            mySimulator->AddState(state);
        }

        return state;
    }

    void FurnaceApp::PrivApplyPreferences()
    {
        const Settings::Preferences& preferences = myPreferences.Get();
        Storage::RunRecorder::Options options;
        options.saveInterval = std::chrono::seconds(std::lround(preferences.GetNumber("Run_Save_Interval")));
        options.rowInterval = std::chrono::seconds(std::lround(preferences.GetNumber("LOG_Window")));
        options.voltage = preferences.GetNumber("Supply_Voltage");
        myRunRecorder.SetOptions(options);
        myLogs.SetLimit(static_cast<std::uint32_t>(std::lround(preferences.GetNumber("LOG_Files_Limit"))));
    }

    void FurnaceApp::PrivUpdateTempChange(const Control::Snapshot& aSnapshot)
    {
        constexpr Control::Millis INTERVAL = std::chrono::seconds(30);
        constexpr float MS_PER_HOUR = 3.6e6F;
        const float kilnTemp = aSnapshot.readings.kilnTemp;
        const Control::Millis elapsed = aSnapshot.totals.time - myRateTime;

        if (aSnapshot.isValid && std::isfinite(kilnTemp) && ((!myHasRateTemp) || (elapsed.count() >= INTERVAL.count())))
        {
            if (myHasRateTemp)
            {
                myTempChange = ((kilnTemp - myRateTemp) * MS_PER_HOUR) / static_cast<float>(elapsed.count());
            }
            myRateTemp = kilnTemp;
            myRateTime = aSnapshot.totals.time;
            myHasRateTemp = true;
        }
    }
}
