#include "Storage/RunRecorder.hpp"

#include "Storage/ProfileText.hpp"
#include "Text/Counting.hpp"
#include "Text/Fields.hpp"

#include <etl/algorithm.h>
#include <etl/to_string.h>

#include <cmath>
#include <limits>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        constexpr const char* PROFILE_FILE = "run-profile";
        constexpr const char* PLACE_FILE = "run-place";
        constexpr const char* HEADER = "time,clock_s,event,segment,target_c,kiln_c,case_c,power_pct,average_a,kwh,place_s,waiting,firmware\n";
        constexpr std::size_t MAX_ROW = 176U;

        void AppendValue(etl::istring& aText, float aValue, std::uint32_t aPrecision)
        {
            etl::format_spec format;
            (void)format.precision(aPrecision);
            (void)aText.append(",");
            if (std::isfinite(aValue))
            {
                (void)etl::to_string(aValue, aText, format, true);
            }
        }
    }

    RunRecorder::RunRecorder(IFileStore& aStore, LogStore& someLogs, LastRunStore& someLastRuns, const FurnaceClock& aClock, const Control::Mailbox& aMailbox, Log::LogService& aLogger)
        : myStore(aStore),
          myLogs(someLogs),
          myLastRuns(someLastRuns),
          myClock(aClock),
          myMailbox(aMailbox),
          myLogger(aLogger)
    {
    }

    void RunRecorder::SetOptions(const Options& someOptions)
    {
        myOptions = someOptions;
    }

    void RunRecorder::Load(SavedRun& aRun)
    {
        aRun.profile.segments.clear();

        if (ReadAll(myStore, Folder::State, PROFILE_FILE, myText))
        {
            if (PrivLoadProfile(aRun.profile))
            {
                // The control loop counts the restored profile and run as its first
                myProfileNumber = 1U;
                PrivLoadPlace(aRun);
            }
            else
            {
                aRun.profile.segments.clear();
                myLogger.Log(Log::LogLevel::Warn, "Storage", "The saved profile is damaged, so it isn't loaded");
            }
        }
    }

    bool RunRecorder::PrivLoadProfile(Furnace::Profile& aProfile)
    {
        // The first line is the profile's file name, the second is the profile, and the last is a checksum
        const etl::string_view text(myText);
        const std::size_t nameEnd = etl::min(text.find('\n'), text.size());
        const std::size_t start = etl::min(Text::Next(nameEnd), text.size());
        const etl::string_view rest = text.substr(start);
        const etl::string_view name = text.substr(0U, nameEnd);
        bool isLoaded = Text::IsSealed(text);

        if (isLoaded)
        {
            ErrorText error;
            isLoaded = ParseProfile(rest.substr(0U, etl::min(rest.find('\n'), rest.size())), aProfile, error);
            aProfile.name.assign(name.begin(), name.end());
            myProfileChecksum = Text::GetChecksum(text);
        }

        return isLoaded;
    }

    void RunRecorder::PrivLoadPlace(SavedRun& aRun)
    {
        if (ReadAll(myStore, Folder::State, PLACE_FILE, myText))
        {
            const etl::string_view text(myText);
            const Furnace::Profile& profile = aRun.profile;
            std::uint32_t checksum = 0U;
            std::uint16_t segment = 0U;
            std::int64_t elapsed = 0;
            bool isInProgress = false;
            bool isMoved = false;
            float charge = 0.0F;
            float kilnTemp = 0.0F;
            std::int64_t runTime = 0;
            std::int64_t waitTime = 0;
            std::uint32_t start = 0U;
            std::uint32_t saved = 0U;
            bool isEnded = false;
            etl::string_view log;

            Text::FieldReader reader(text);
            reader.ReadWhole("profile", checksum);
            reader.ReadFlag("in_progress", isInProgress);
            reader.ReadWhole("segment", segment);
            reader.Read("elapsed_ms", elapsed);
            reader.ReadFlag("moved", isMoved);
            reader.Read("amp_seconds", charge);
            reader.Read("kiln_temp", kilnTemp);
            reader.ReadWhole("clock_s", saved);
            reader.Read("run_ms", runTime);
            reader.Read("wait_ms", waitTime);
            reader.ReadWhole("start_s", start);
            reader.ReadFlag("ended", isEnded);
            reader.Read("log", log);

            const std::size_t index = segment;
            const bool isWhole = Text::IsSealed(text);
            bool isValid = reader.IsValid() && isWhole && (checksum == myProfileChecksum) && (index < profile.segments.size()) &&
                           (log.size() <= myRunLog.max_size());
            if (isValid)
            {
                const Furnace::ProfileSegment& current = profile.segments.at(index);
                const Control::Millis length = Control::Millis(current.rampTime) + Control::Millis(current.dwellTime);
                isValid = (elapsed >= 0) && (elapsed < length.count());
            }

            if (!isValid)
            {
                myLogger.Log(Log::LogLevel::Warn, "Storage", "The saved place doesn't fit the profile, so it starts from the beginning");
            }
            else
            {
                aRun.place.segment = segment;
                aRun.place.elapsed = Control::Millis(elapsed);
            }

            if (isValid && isInProgress)
            {
                aRun.place.isMoved = isMoved;
                aRun.place.charge = static_cast<double>(charge);
                aRun.place.runTime = Control::Millis(runTime);
                aRun.place.waitTime = Control::Millis(waitTime);
                aRun.place.isEnded = isEnded;
                aRun.place.isInProgress = true;
                myRunStart = start;
                myOpenRunNumber = 1U;
                myOpenRun.end = saved;
                myRunLog.assign(log.begin(), log.end());
                myRunNumber = 1U;
                myRestoredTemp = kilnTemp;
            }
        }
    }

    void RunRecorder::Update(const Control::Snapshot& aSnapshot)
    {
        if (aSnapshot.isValid)
        {
            // First, so a power cut can't lose the figures once the run is gone
            PrivUpdateLastRun(aSnapshot);
            PrivUpdateStartTimes(aSnapshot);

            if (aSnapshot.profileNumber != myProfileNumber)
            {
                PrivSaveProfile(aSnapshot);
            }

            const bool wasRunning = myState == Control::State::ProfileRunning;
            const bool isRunning = aSnapshot.state == Control::State::ProfileRunning;

            PrivUpdateLog(aSnapshot);

            // While running, a jump is saved with the next regular save
            const bool isMoved = (aSnapshot.jumpNumber != myJumpNumber) && (!isRunning);
            const bool hasEnded = aSnapshot.place.isEnded && (!myWasEnded);
            myWasEnded = aSnapshot.place.isEnded;
            if ((wasRunning != isRunning) || isMoved || hasEnded)
            {
                myIsPlaceDue = true;
                mySaveTime = aSnapshot.totals.time - myOptions.saveInterval;
            }
            if (isRunning)
            {
                myIsPlaceDue = true;
                myRestoredTemp.reset();
            }
            if (myIsPlaceDue && ((aSnapshot.totals.time - mySaveTime).count() >= myOptions.saveInterval.count()))
            {
                PrivSavePlace(aSnapshot);
            }

            myState = aSnapshot.state;
            myJumpNumber = aSnapshot.jumpNumber;
        }
    }

    void RunRecorder::Flush(const Control::Snapshot& aSnapshot)
    {
        PrivWriteRows();
        if (myIsPlaceDue || (aSnapshot.state == Control::State::ProfileRunning))
        {
            PrivSavePlace(aSnapshot);
        }
    }

    float RunRecorder::GetEnergy(const Control::Snapshot& aSnapshot) const
    {
        return ToEnergy(PrivIsManual(aSnapshot.state) ? aSnapshot.holdCharge : aSnapshot.place.charge, myOptions.voltage);
    }

    std::int64_t RunRecorder::GetStartTimeMs(const Control::Snapshot& aSnapshot) const
    {
        std::int64_t start = 0;
        if (PrivIsManual(aSnapshot.state))
        {
            start = (aSnapshot.holdNumber == myTimedHoldNumber) ? myClock.ToTimeMs(myHoldStart) : 0;
        }
        else if (aSnapshot.place.isInProgress || (aSnapshot.state == Control::State::ProfileCompleted))
        {
            start = myClock.ToTimeMs(myRunStart);
        }
        else
        {
            // Nothing has begun
        }
        return start;
    }

    void RunRecorder::PrivUpdateLastRun(const Control::Snapshot& aSnapshot)
    {
        const Control::RunPlace& place = aSnapshot.place;
        const bool isSameRun = (aSnapshot.profileNumber == myProfileNumber) && (aSnapshot.runNumber == myOpenRunNumber);
        const bool isOpen = place.isInProgress && (!place.isEnded);

        // The figures still belong to a run that has just completed, or been stopped for an hour
        if (isSameRun && (myIsRunOpen || isOpen))
        {
            if ((aSnapshot.state == Control::State::ProfileRunning) || (aSnapshot.state == Control::State::ProfilePaused))
            {
                myOpenRun.end = myClock.GetSeconds();
            }
            myOpenRun.charge = place.charge;
            myOpenRun.time = place.runTime;
            myOpenRun.isCurrentCalibrated = aSnapshot.calibration.isCalibrated;
            myOpenRunName = aSnapshot.profileName;
        }

        if (myIsRunOpen && ((!isSameRun) || (!isOpen)))
        {
            myLastRuns.Set(etl::string_view(myOpenRunName), myOpenRun);
        }

        if (isOpen && (!isSameRun))
        {
            myOpenRun.end = myClock.GetSeconds();
            myOpenRun.charge = place.charge;
            myOpenRun.time = place.runTime;
            myOpenRun.isCurrentCalibrated = aSnapshot.calibration.isCalibrated;
            myOpenRunName = aSnapshot.profileName;
        }
        myIsRunOpen = isOpen;
    }

    void RunRecorder::PrivUpdateStartTimes(const Control::Snapshot& aSnapshot)
    {
        if ((aSnapshot.runNumber != myOpenRunNumber) && aSnapshot.place.isInProgress)
        {
            myOpenRunNumber = aSnapshot.runNumber;
            myRunStart = PrivGetStart(aSnapshot.place.runTime + aSnapshot.place.stoppedTime);
        }
        if ((aSnapshot.holdNumber != myTimedHoldNumber) && (aSnapshot.state == Control::State::ManualHolding))
        {
            myTimedHoldNumber = aSnapshot.holdNumber;
            myHoldStart = PrivGetStart(aSnapshot.holdTime);
        }
    }

    std::uint32_t RunRecorder::PrivGetStart(Control::Millis aTimeSince) const
    {
        const Control::Millis start = Control::Millis(myClock.GetMs()) - aTimeSince;
        return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(start).count());
    }

    std::optional<float> RunRecorder::GetRestoredTemp() const
    {
        return myRestoredTemp;
    }

    void RunRecorder::PrivRemove(const char* aName)
    {
        const bool exists = myStore.GetSize(Folder::State, aName).has_value();
        if (exists)
        {
            if (!myStore.Remove(Folder::State, aName))
            {
                myLogger.Log(Log::LogLevel::Error, "Storage", "Can't delete {}", aName);
            }
        }
    }

    void RunRecorder::PrivSaveProfile(const Control::Snapshot& aSnapshot)
    {
        myProfileNumber = aSnapshot.profileNumber;
        myRestoredTemp.reset();
        myIsPlaceDue = false;
        myMailbox.GetProfile(myProfile);

        // The place goes first, so that it can never be used with another profile
        PrivRemove(PLACE_FILE);
        if (myProfile.segments.empty())
        {
            PrivRemove(PROFILE_FILE);
        }
        else
        {
            myText = myProfile.name;
            (void)myText.append("\n");
            WriteProfile(myProfile, myText);
            (void)myText.append("\n");
            Text::Seal(myText);
            myProfileChecksum = Text::GetChecksum(etl::string_view(myText));
            if (!myStore.Write(Folder::State, PROFILE_FILE, etl::string_view(myText)))
            {
                myLogger.Log(Log::LogLevel::Error, "Storage", "Can't save the loaded profile, so it won't survive a restart");
            }
        }
    }

    void RunRecorder::PrivSavePlace(const Control::Snapshot& aSnapshot)
    {
        const Control::RunPlace& place = aSnapshot.place;
        mySaveTime = aSnapshot.totals.time;
        myText.clear();
        Text::AddField(myText, "profile", static_cast<std::int64_t>(myProfileChecksum));
        Text::AddField(myText, "log", etl::string_view(myRunLog));
        Text::AddField(myText, "clock_s", static_cast<std::int64_t>(myClock.GetSeconds()));
        Text::AddFlag(myText, "in_progress", place.isInProgress);
        Text::AddField(myText, "segment", static_cast<std::int64_t>(place.segment));
        Text::AddField(myText, "elapsed_ms", static_cast<std::int64_t>(place.elapsed.count()));
        Text::AddFlag(myText, "moved", place.isMoved);
        Text::AddField(myText, "kiln_temp", std::isfinite(aSnapshot.readings.kilnTemp) ? aSnapshot.readings.kilnTemp : 0.0F);
        Text::AddField(myText, "amp_seconds", static_cast<float>(place.charge));
        Text::AddField(myText, "run_ms", static_cast<std::int64_t>(place.runTime.count()));
        Text::AddField(myText, "wait_ms", static_cast<std::int64_t>(place.waitTime.count()));
        Text::AddField(myText, "start_s", static_cast<std::int64_t>(myRunStart));
        Text::AddFlag(myText, "ended", place.isEnded);
        Text::Seal(myText);

        const bool isSaved = myStore.Write(Folder::State, PLACE_FILE, etl::string_view(myText));
        myIsPlaceDue = !isSaved;
        if ((!isSaved) && (!myHasWriteFailed))
        {
            myLogger.Log(Log::LogLevel::Error, "Storage", "Can't save the run's place; still trying");
        }
        myHasWriteFailed = !isSaved;
    }

    void RunRecorder::PrivUpdateLog(const Control::Snapshot& aSnapshot)
    {
        const bool isRunning = aSnapshot.state == Control::State::ProfileRunning;
        const bool isHeating = PrivIsHeating(aSnapshot.state);
        const auto segment = static_cast<std::uint32_t>(aSnapshot.segment);
        const bool isNewRun = isRunning && (aSnapshot.runNumber != myRunNumber);
        const bool hasChanged = (aSnapshot.state != myState) || isNewRun;

        if (hasChanged && (!myLog.empty()))
        {
            etl::string<16> event("stop");
            if (aSnapshot.state == Control::State::Fault)
            {
                event = "fault ";
                (void)etl::to_string(static_cast<std::uint16_t>(aSnapshot.fault), event, true);
            }
            else if (aSnapshot.state == Control::State::ProfileCompleted)
            {
                event = "completed";
            }
            else if ((aSnapshot.state == Control::State::ProfilePaused) || (aSnapshot.state == Control::State::ManualPaused))
            {
                event = "lid open";
            }
            else
            {
                // Stopped, or switched off
            }
            PrivAddRow(aSnapshot, etl::string_view(event));
            PrivWriteRows();
            myLog.clear();
        }

        if (hasChanged && isHeating && (myOptions.rowInterval.count() > 0))
        {
            const bool isSameHold = (!isRunning) && (aSnapshot.holdNumber == myHoldNumber) && (!myHoldLog.empty());
            const bool isResumed = (isRunning && (!isNewRun) && (!myRunLog.empty())) || isSameHold;
            if (isResumed)
            {
                myLog = isRunning ? myRunLog : myHoldLog;
            }
            else
            {
                etl::string_view title = isRunning ? etl::string_view(aSnapshot.profileName) : etl::string_view("manual");
                if (title.ends_with(".json"))
                {
                    title.remove_suffix(5U);
                }
                PrivStartLog(aSnapshot, title);
            }
            myRowTotals = aSnapshot.totals;
            myWriteTime = aSnapshot.totals.time;
            PrivAddRow(aSnapshot, isResumed ? etl::string_view("resume") : etl::string_view("start"));
        }
        else if (!myLog.empty())
        {
            const bool isJump = isRunning && (aSnapshot.jumpNumber != myJumpNumber);
            const bool isNewSegment = isRunning && (segment != mySegment);
            if (isJump || isNewSegment || ((aSnapshot.totals.time - myRowTotals.time).count() >= myOptions.rowInterval.count()))
            {
                const etl::string_view event(isNewSegment ? "segment" : "");
                PrivAddRow(aSnapshot, isJump ? etl::string_view("jump") : event);
            }

            constexpr Control::Millis WRITE_INTERVAL = std::chrono::minutes(5);
            if ((myRows.available() < MAX_ROW) || ((aSnapshot.totals.time - myWriteTime).count() >= WRITE_INTERVAL.count()))
            {
                PrivWriteRows();
                myWriteTime = aSnapshot.totals.time;
            }
        }
        else
        {
            // Nothing to log
        }

        mySegment = segment;
        if (isRunning)
        {
            myRunNumber = aSnapshot.runNumber;
        }
    }

    void RunRecorder::PrivStartLog(const Control::Snapshot& aSnapshot, const etl::string_view& aTitle)
    {
        myLog.clear();
        constexpr std::uint32_t DIGITS = 5U;
        etl::format_spec format;
        (void)format.width(DIGITS).fill('0');
        (void)etl::to_string(myLogs.GetNextNumber(), myLog, format);
        (void)myLog.append("_");
        (void)myLog.append(aTitle.begin(), aTitle.end());
        (void)myLog.append(".csv");
        (void)myRows.append(HEADER);

        if (aSnapshot.state == Control::State::ProfileRunning)
        {
            myRunLog = myLog;
        }
        else
        {
            myHoldLog = myLog;
            myHoldNumber = aSnapshot.holdNumber;
        }
    }

    void RunRecorder::PrivAddRow(const Control::Snapshot& aSnapshot, const etl::string_view& anEvent)
    {
        constexpr double MS_PER_SECOND = 1000.0;
        const bool isManual = myLog != myRunLog;
        const std::uint32_t segment = isManual ? 0U : static_cast<std::uint32_t>(aSnapshot.segment);
        const double seconds = static_cast<double>((aSnapshot.totals.time - myRowTotals.time).count()) / MS_PER_SECOND;
        double current = 0.0;
        double power = 0.0;
        if (seconds > 0.0)
        {
            current = (aSnapshot.totals.charge - myRowTotals.charge) / seconds;
            power = (aSnapshot.totals.power - myRowTotals.power) / seconds;
        }
        myRowTotals = aSnapshot.totals;

        if (myRows.available() >= MAX_ROW)
        {
            const std::int64_t time = myClock.GetTimeMs();
            if (time != 0)
            {
                Text::AppendTime(myRows, time);
            }
            (void)myRows.append(",");
            (void)etl::to_string(myClock.GetSeconds(), myRows, true);
            (void)myRows.append(",");
            (void)myRows.append(anEvent.begin(), anEvent.end());
            (void)myRows.append(",");
            (void)etl::to_string(segment, myRows, true);
            AppendValue(myRows, aSnapshot.targetTemp, 1U);
            AppendValue(myRows, aSnapshot.readings.kilnTemp, 1U);
            AppendValue(myRows, aSnapshot.readings.caseTemp, 1U);
            AppendValue(myRows, static_cast<float>(power), 0U);
            AppendValue(myRows, static_cast<float>(current), 1U);
            AppendValue(myRows, ((myOptions.voltage > 0.0F) && aSnapshot.calibration.isCalibrated) ? ToEnergy(isManual ? aSnapshot.holdCharge : aSnapshot.place.charge, myOptions.voltage) : std::numeric_limits<float>::quiet_NaN(), 3U);
            (void)myRows.append(",");
            if (!isManual)
            {
                (void)etl::to_string(static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::seconds>(aSnapshot.profileElapsed).count()), myRows, true);
            }
            (void)myRows.append(aSnapshot.isWaitingForTemperature ? ",1," : ",0,");
            const bool isStart = anEvent == "start";
            const bool isResume = anEvent == "resume";
            if (isStart || isResume)
            {
                (void)myRows.append(myOptions.version);
            }
            (void)myRows.append("\n");
        }
    }

    void RunRecorder::PrivWriteRows()
    {
        if ((!myRows.empty()) && (!myLog.empty()))
        {
            if (myLogs.Append(etl::string_view(myLog), etl::string_view(myRows), etl::string_view(myRunLog)))
            {
                myRows.clear();
            }
            else
            {
                myLogger.Log(Log::LogLevel::Error, "Storage", "Can't write to the run log {}", myLog.c_str());
                if (myRows.available() < MAX_ROW)
                {
                    myRows.clear();
                }
            }
        }
    }

    bool RunRecorder::PrivIsManual(Control::State aState)
    {
        return (aState == Control::State::ManualChecking) || (aState == Control::State::ManualHolding) ||
               (aState == Control::State::ManualIdle) || (aState == Control::State::ManualPaused);
    }

    bool RunRecorder::PrivIsHeating(Control::State aState)
    {
        return (aState == Control::State::ProfileRunning) || (aState == Control::State::ManualHolding);
    }
}
