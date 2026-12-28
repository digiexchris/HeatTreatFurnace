#include "App/FurnaceApp.hpp"

#include "Communication/SnapshotConverter.hpp"

#include <cmath>

namespace HeatTreatFurnace::App
{
    FurnaceApp::FurnaceApp(const Platform& aPlatform)
        : Communication::IStateProvider(),
          mySimulator(aPlatform.simulator),
          myLogger(aPlatform.logger),
          mySystemInfo(aPlatform.systemInfo),
          myClock(aPlatform.files, aPlatform.logger),
          myLastRuns(aPlatform.files, myClock, aPlatform.logger),
          myProfiles(aPlatform.files, myLastRuns),
          myPreferences(aPlatform.files, aPlatform.logger),
          myLogs(aPlatform.files, aPlatform.logger),
          myHistory(aPlatform.files, aPlatform.history, aPlatform.historyInterval, aPlatform.logger),
          mySafetyStorage(aPlatform.files),
          mySafetyRecorder(mySafetyStorage, aPlatform.logger),
          myRunRecorder(aPlatform.files, myLogs, myLastRuns, myClock, myMailbox, aPlatform.logger),
          myElements(aPlatform.files, aPlatform.logger),
          myMessageHandler(myMailbox, aPlatform.transport, *this,
                           Communication::Stores{myProfiles, myPreferences, myLogs, myHistory, myElements, myClock, aPlatform.systemInfo, myLastRuns},
                           aPlatform.logger, aPlatform.simulator),
          myPanel(Panel::FrontPanel::Services{myMailbox, myProfiles, myPreferences, aPlatform.logger})
    {
    }

    void FurnaceApp::Load()
    {
        myPreferences.Load();
        PrivApplyPreferences();
        myHistory.Load();
        myClock.Load(myHistory.GetLatest());
        myLastRuns.Load();
    }

    void FurnaceApp::Restore(Control::ControlLoop& aLoop)
    {
        aLoop.Restore(mySafetyRecorder.Load());
        aLoop.RestoreElements(myElements.Load());
        myRunRecorder.Load(mySavedRun);
        if (!mySavedRun.profile.segments.empty())
        {
            // If it's refused, the recorder sees that nothing is loaded and deletes what was saved
            const bool isRestored = aLoop.RestoreRun(mySavedRun.profile, mySavedRun.place);
            myLogger.Log(isRestored ? Log::LogLevel::Info : Log::LogLevel::Error, "Storage",
                         isRestored ? "Restored the loaded profile" : "The saved profile doesn't fit the current limits, so it isn't loaded");
        }
    }

    void FurnaceApp::SetInternetTime(std::int64_t aTimeMs)
    {
        myClock.SetTime(aTimeMs, Storage::TimeSource::Internet);
    }

    void FurnaceApp::Update(Control::Millis anUptime)
    {
        const Control::Snapshot snapshot = myMailbox.GetSnapshot();
        myClock.Update(anUptime);

        // Before anything slower, so a fault is saved as soon as possible
        mySafetyRecorder.Update(snapshot, myClock.GetTimeMs());
        PrivPassReplies();
        PrivApplyPreferences();
        myRunRecorder.Update(snapshot);
        myHistory.Update(snapshot, myClock.GetSeconds());
        if (myClock.GetChangeNumber() != myClockChange)
        {
            myClockChange = myClock.GetChangeNumber();
            myLastRuns.UpdateDates();
        }
        if (snapshot.isValid)
        {
            myElements.Update(snapshot.elements);
        }
        PrivUpdateTempChange(snapshot);
    }

    void FurnaceApp::Flush()
    {
        myRunRecorder.Flush(myMailbox.GetSnapshot());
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
        return (myMailbox.GetSnapshot().state == Control::State::Off) ? etl::string_view() : etl::string_view("Set the mode to Off, then press Upload Firmware again.");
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

    Panel::FrontPanel& FurnaceApp::GetPanel() &
    {
        return myPanel;
    }

    Communication::FurnaceStateData FurnaceApp::GetCurrentState() const
    {
        const Control::Snapshot snapshot = myMailbox.GetSnapshot();
        const std::optional<float> restoredTemp = myRunRecorder.GetRestoredTemp();
        Communication::FurnaceStateData state;

        Communication::FillState(snapshot, myClock.GetTimeMs(), myPreferences.Get().GetEquipment(), state);
        state.clockMs = myClock.GetMs();
        state.timeSource = Communication::ToMessage(myClock.GetSource());
        state.tempChange = myTempChange;
        state.energy = myRunRecorder.GetEnergy(snapshot);
        state.startTimeMs = myRunRecorder.GetStartTimeMs(snapshot);

        const float voltage = myPreferences.Get().GetNumber("Supply_Voltage");
        constexpr float PERCENT = 100.0F;
        constexpr float WATTS_PER_KW = 1000.0F;
        state.isVoltageKnown = voltage > 0.0F;
        if (snapshot.calibration.isCalibrated)
        {
            state.powerKw = ((snapshot.power / PERCENT) * snapshot.expectedCurrent * voltage) / WATTS_PER_KW;
        }

        if (myPreferences.Get().GetNumber("Drift_Reminder") > 0.0F)
        {
            state.driftPercent = static_cast<int16_t>(myElements.GetNotice());
        }

        const std::optional<Storage::LastRun> lastRun = myLastRuns.Find(etl::string_view(snapshot.profileName));
        if (lastRun.has_value())
        {
            state.lastRun = Communication::Describe(*lastRun, voltage);
        }
        state.isRestored = restoredTemp.has_value();
        state.restoredKilnTemp = restoredTemp.value_or(0.0F);
        if (mySimulator != nullptr)
        {
            mySimulator->AddState(state);
        }

        return state;
    }

    void FurnaceApp::PrivPassReplies()
    {
        Control::Reply reply;
        while (myMailbox.TakeReply(reply))
        {
            if (reply.ticket == Panel::FrontPanel::TICKET)
            {
                myPanel.OnReply(reply);
            }
            else
            {
                myMessageHandler.SendReply(reply);
            }
        }
    }

    void FurnaceApp::PrivApplyPreferences()
    {
        const Settings::Preferences& preferences = myPreferences.Get();
        Storage::RunRecorder::Options options;
        options.saveInterval = std::chrono::seconds(std::lround(preferences.GetNumber("Run_Save_Interval")));
        options.rowInterval = std::chrono::seconds(std::lround(preferences.GetNumber("LOG_Window")));
        options.voltage = preferences.GetNumber("Supply_Voltage");
        options.version = mySystemInfo.GetVersion();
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
