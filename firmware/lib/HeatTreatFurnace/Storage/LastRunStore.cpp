#include "Storage/LastRunStore.hpp"

#include "Text/Counting.hpp"
#include "Text/Fields.hpp"

#include <etl/algorithm.h>
#include <etl/to_string.h>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        constexpr const char* FILE_NAME = "last-runs";

        /// Take the text up to the next space off the front
        [[nodiscard]] etl::string_view TakeWord(etl::string_view& aText)
        {
            const std::size_t end = etl::min(aText.find(' '), aText.size());
            const etl::string_view word = aText.substr(0U, end);
            aText.remove_prefix(etl::min(Text::Next(end), aText.size()));
            return word;
        }
    }

    float ToEnergy(double aCharge, float aVoltage)
    {
        constexpr double JOULES_PER_KWH = 3.6e6;
        return static_cast<float>((aCharge * static_cast<double>(aVoltage)) / JOULES_PER_KWH);
    }

    LastRunStore::LastRunStore(IFileStore& aStore, const FurnaceClock& aClock, Log::LogService& aLogger)
        : myStore(aStore),
          myClock(aClock),
          myLogger(aLogger)
    {
    }

    void LastRunStore::Load()
    {
        myEntries.clear();
        if (ReadAll(myStore, Folder::State, FILE_NAME, myText))
        {
            etl::string_view rest(myText);
            if (Text::IsSealed(rest))
            {
                Entry entry;
                while (PrivTake(rest, entry) && (!myEntries.full()))
                {
                    myEntries.push_back(entry);
                }
            }
            else
            {
                myLogger.Log(Log::LogLevel::Warn, "Storage", "The saved last runs are damaged, so they aren't shown");
            }
        }
    }

    bool LastRunStore::PrivTake(etl::string_view& aText, Entry& anEntry)
    {
        bool isTaken = false;
        etl::string_view name;
        etl::string_view value;
        bool hasField = Text::TakeField(aText, name, value);
        while (hasField && (!isTaken))
        {
            // Milliseconds, amp-seconds, end time, calibrated, edited, end in clock seconds
            LastRun run;
            std::int64_t time = 0;
            float charge = 0.0F;
            std::int64_t isCalibrated = 0;
            std::int64_t isEdited = 0;
            const bool hasTime = Text::ToNumber(TakeWord(value), time);
            const bool hasCharge = Text::ToNumber(TakeWord(value), charge);
            const bool hasEnd = Text::ToNumber(TakeWord(value), run.endTimeMs);
            const bool hasCalibrated = Text::ToNumber(TakeWord(value), isCalibrated);
            const bool hasEdited = Text::ToNumber(TakeWord(value), isEdited);
            std::int64_t end = 0;
            const bool hasClock = Text::ToNumber(TakeWord(value), end) && (end >= 0) && (end <= static_cast<std::int64_t>(UINT32_MAX));
            // The checksum is a single number, so it's left out here
            isTaken = hasTime && hasCharge && hasEnd && hasCalibrated && hasEdited && hasClock && (name.size() <= anEntry.name.max_size());
            if (isTaken)
            {
                run.time = Control::Millis(time);
                run.charge = static_cast<double>(charge);
                run.isCurrentCalibrated = isCalibrated != 0;
                run.isEdited = isEdited != 0;
                run.end = static_cast<std::uint32_t>(end);
                anEntry.name.assign(name.begin(), name.end());
                anEntry.run = run;
            }
            else
            {
                hasField = Text::TakeField(aText, name, value);
            }
        }
        return isTaken;
    }

    void LastRunStore::Set(const etl::string_view& aName, const LastRun& aRun)
    {
        if (PrivPut(aName, aRun))
        {
            PrivSave();
        }
    }

    bool LastRunStore::PrivPut(const etl::string_view& aName, const LastRun& aRun)
    {
        const bool hasProfile = myStore.GetSize(Folder::Profiles, aName).has_value();
        if (hasProfile)
        {
            LastRun run = aRun;
            PrivSetDate(run);
            const std::size_t index = PrivFindIndex(aName);
            if (index < myEntries.size())
            {
                myEntries.at(index).run = run;
            }
            else
            {
                if (myEntries.full())
                {
                    // Only possible if profiles were deleted some other way
                    (void)myEntries.erase(myEntries.begin());
                }
                Entry entry;
                entry.name.assign(aName.begin(), aName.end());
                entry.run = run;
                myEntries.push_back(entry);
            }
        }
        return hasProfile;
    }

    etl::string_view LastRunStore::Write()
    {
        PrivWrite(true);
        return etl::string_view(myText);
    }

    bool LastRunStore::IsValid(const etl::string_view& aText)
    {
        return Text::IsSealed(aText);
    }

    void LastRunStore::Restore(const etl::string_view& aText)
    {
        etl::string_view rest = aText;
        Entry entry;
        bool hasChanged = false;
        while (PrivTake(rest, entry))
        {
            const bool isPut = PrivPut(etl::string_view(entry.name), entry.run);
            hasChanged = hasChanged || isPut;
        }
        if (hasChanged)
        {
            PrivSave();
        }
    }

    std::optional<LastRun> LastRunStore::Find(const etl::string_view& aName) const
    {
        std::optional<LastRun> run;
        const std::size_t index = PrivFindIndex(aName);
        if (index < myEntries.size())
        {
            LastRun found = myEntries.at(index).run;
            PrivSetDate(found);
            run = found;
        }
        return run;
    }

    void LastRunStore::UpdateDates()
    {
        bool hasChanged = false;
        for (Entry& entry : myEntries)
        {
            const std::int64_t before = entry.run.endTimeMs;
            PrivSetDate(entry.run);
            hasChanged = hasChanged || (entry.run.endTimeMs != before);
        }
        if (hasChanged)
        {
            PrivSave();
        }
    }

    void LastRunStore::PrivSetDate(LastRun& aRun) const
    {
        // A run from a backup has no clock time, because it may be from another controller
        const std::int64_t end = (aRun.end != 0U) ? myClock.ToTimeMs(aRun.end) : 0;
        aRun.endTimeMs = (end != 0) ? end : aRun.endTimeMs;
    }

    void LastRunStore::MarkEdited(const etl::string_view& aName)
    {
        const std::size_t index = PrivFindIndex(aName);
        if (index < myEntries.size())
        {
            myEntries.at(index).run.isEdited = true;
            PrivSave();
        }
    }

    void LastRunStore::Remove(const etl::string_view& aName)
    {
        const auto* const entry = etl::find_if(myEntries.cbegin(), myEntries.cend(),
                                               [&aName](const Entry& anEntry) { return etl::string_view(anEntry.name) == aName; });
        if (entry != myEntries.cend())
        {
            (void)myEntries.erase(entry);
            PrivSave();
        }
    }

    std::size_t LastRunStore::PrivFindIndex(const etl::string_view& aName) const
    {
        std::size_t found = myEntries.size();
        std::size_t index = 0U;
        for (const Entry& entry : myEntries)
        {
            if (etl::string_view(entry.name) == aName)
            {
                found = index;
            }
            index = Text::Next(index);
        }
        return found;
    }

    void LastRunStore::PrivWrite(bool anIsBackup)
    {
        myText.clear();
        for (const Entry& entry : myEntries)
        {
            LastRun run = entry.run;
            PrivSetDate(run);
            etl::string<96> value;
            etl::format_spec format;
            (void)format.precision(1U);
            (void)etl::to_string(static_cast<std::int64_t>(entry.run.time.count()), value);
            (void)value.append(" ");
            (void)etl::to_string(static_cast<float>(entry.run.charge), value, format, true);
            (void)value.append(" ");
            (void)etl::to_string(run.endTimeMs, value, true);
            (void)value.append(entry.run.isCurrentCalibrated ? " 1" : " 0");
            (void)value.append(entry.run.isEdited ? " 1 " : " 0 ");
            (void)etl::to_string(anIsBackup ? 0U : run.end, value, true);
            Text::AddField(myText, entry.name.c_str(), etl::string_view(value));
        }
        Text::Seal(myText);
    }

    void LastRunStore::PrivSave()
    {
        PrivWrite(false);
        if (!myStore.Write(Folder::State, FILE_NAME, etl::string_view(myText)))
        {
            myLogger.Log(Log::LogLevel::Error, "Storage", "Can't save the last run of each profile");
        }
    }
}
