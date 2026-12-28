#include "Storage/FurnaceClock.hpp"

#include "Text/Counting.hpp"
#include "Text/Fields.hpp"

#include <etl/algorithm.h>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        constexpr const char* FILE_NAME = "clock";
        constexpr const char* START_FIELD = "start";
        constexpr const char* ZERO_FIELD = "zero_ms";
        // Anything outside 2026 to 2100 is a clock that isn't set
        constexpr std::int64_t MIN_TIME_MS = 1767225600000;
        constexpr std::int64_t MAX_TIME_MS = 4102444800000;

        [[nodiscard]] std::int64_t Date(std::int64_t aZeroMs, Control::Millis aTime)
        {
            const Control::Millis date = Control::Millis(aZeroMs) + aTime;
            return (aZeroMs != 0) ? date.count() : 0;
        }
    }

    FurnaceClock::FurnaceClock(IFileStore& aStore, Log::LogService& aLogger)
        : myStore(aStore),
          myLogger(aLogger)
    {
    }

    void FurnaceClock::Load(std::uint32_t aLatest)
    {
        etl::string<2048> text;
        myStartups.clear();
        if (ReadAll(myStore, Folder::State, FILE_NAME, text))
        {
            etl::string_view rest(text);
            if (Text::IsSealed(rest))
            {
                etl::string_view name;
                etl::string_view value;
                bool hasField = Text::TakeField(rest, name, value);
                while (hasField && (!myStartups.full()))
                {
                    std::int64_t number = 0;
                    const bool isNumber = Text::ToNumber(value, number);
                    const bool isZero = (name == ZERO_FIELD) && (!myStartups.empty());
                    const bool isStart = (name == START_FIELD) && (number >= 0) && (number <= static_cast<std::int64_t>(UINT32_MAX));
                    if (isNumber && isStart)
                    {
                        Startup startup;
                        startup.start = static_cast<std::uint32_t>(number);
                        myStartups.push_back(startup);
                    }
                    else if (isNumber && isZero)
                    {
                        myStartups.back().zeroMs = number;
                    }
                    else
                    {
                        // The checksum
                    }
                    hasField = Text::TakeField(rest, name, value);
                }
            }
            else
            {
                myLogger.Log(Log::LogLevel::Warn, "Storage", "The saved dates are damaged, so older history and logs have none");
            }
        }

        const std::uint32_t before = myStartups.empty() ? 0U : myStartups.back().start;
        const std::uint32_t latest = etl::max(before, aLatest);
        if (myStartups.full())
        {
            (void)myStartups.erase(myStartups.begin());
        }
        Startup startup;
        startup.start = Text::Add(latest, STARTUP_STEP);
        myStartups.push_back(startup);
        PrivSave();
    }

    void FurnaceClock::Update(Control::Millis anUptime)
    {
        myUptime = anUptime;
    }

    void FurnaceClock::SetTime(std::int64_t aTimeMs, TimeSource aSource)
    {
        const bool isPlausible = (aTimeMs >= MIN_TIME_MS) && (aTimeMs <= MAX_TIME_MS);
        const bool isBetter = (aSource == TimeSource::Internet) || (mySource == TimeSource::None);

        if (isPlausible && isBetter && (!myStartups.empty()))
        {
            constexpr Control::Millis MIN_CHANGE = std::chrono::seconds(1);
            const Control::Millis zero = Control::Millis(aTimeMs) - Control::Millis(GetMs());
            const Control::Millis change = std::chrono::abs(zero - Control::Millis(myStartups.back().zeroMs));
            const bool isNewSource = aSource != mySource;
            // Internet time comes again and again, always slightly different
            if (isNewSource || (change.count() >= MIN_CHANGE.count()))
            {
                myStartups.back().zeroMs = zero.count();
                myChangeNumber = Control::NextCount(myChangeNumber);
                PrivSave();
            }
            mySource = aSource;
        }
    }

    std::uint32_t FurnaceClock::GetSeconds() const
    {
        return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(Control::Millis(GetMs())).count());
    }

    std::int64_t FurnaceClock::GetMs() const
    {
        const std::uint32_t start = myStartups.empty() ? 0U : myStartups.back().start;
        const Control::Millis time = std::chrono::seconds(start) + myUptime;
        return time.count();
    }

    std::int64_t FurnaceClock::GetTimeMs() const
    {
        std::int64_t zero = 0;
        if (!myStartups.empty())
        {
            zero = myStartups.back().zeroMs;
        }
        return Date(zero, Control::Millis(GetMs()));
    }

    std::int64_t FurnaceClock::ToTimeMs(std::uint32_t someSeconds) const
    {
        std::int64_t zero = 0;
        for (const Startup& startup : myStartups)
        {
            if (startup.start <= someSeconds)
            {
                zero = startup.zeroMs;
            }
        }
        return Date(zero, std::chrono::seconds(someSeconds));
    }

    TimeSource FurnaceClock::GetSource() const
    {
        return mySource;
    }

    const FurnaceClock::Startups& FurnaceClock::GetStartups() const&
    {
        return myStartups;
    }

    std::uint32_t FurnaceClock::GetChangeNumber() const
    {
        return myChangeNumber;
    }

    void FurnaceClock::PrivSave()
    {
        etl::string<2048> text;
        for (const Startup& startup : myStartups)
        {
            Text::AddField(text, START_FIELD, static_cast<std::int64_t>(startup.start));
            Text::AddField(text, ZERO_FIELD, startup.zeroMs);
        }
        Text::Seal(text);
        if (!myStore.Write(Folder::State, FILE_NAME, etl::string_view(text)))
        {
            myLogger.Log(Log::LogLevel::Error, "Storage", "Can't save the date, so it will be lost after a restart");
        }
    }
}
