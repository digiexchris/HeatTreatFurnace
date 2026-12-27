#include "Storage/HistoryStore.hpp"

#include "Text/Counting.hpp"
#include "Text/Fields.hpp"

#include <etl/algorithm.h>
#include <etl/array.h>
#include <etl/to_string.h>

#include <cmath>
#include <limits>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        /// Each holds half of the buffer, so the two older ones always cover all of it
        constexpr std::uint32_t FILE_COUNT = 3U;
        constexpr etl::array<const char*, FILE_COUNT> FILES{{"history-0", "history-1", "history-2"}};
        constexpr std::size_t MAX_ROW = 64U;
        constexpr std::int64_t MS_PER_SECOND = 1000;

        [[nodiscard]] std::int16_t ToTenths(float aValue)
        {
            constexpr float TENTHS = 10.0F;
            constexpr float LIMIT = 32000.0F;
            const float value = std::isfinite(aValue) ? etl::clamp(aValue * TENTHS, -LIMIT, LIMIT) : 0.0F;
            return static_cast<std::int16_t>(std::lround(value));
        }

        void AppendNumber(etl::istring& aText, std::int64_t aValue, const char* anEnd)
        {
            (void)etl::to_string(aValue, aText, true);
            (void)aText.append(anEnd);
        }

        /// Take a number up to a separator. Returns false if it isn't a number that fits
        template <typename T>
        [[nodiscard]] bool TakeNumber(etl::string_view& aText, T& aValue)
        {
            const std::size_t end = etl::min(aText.find(','), aText.size());
            std::int64_t value = 0;
            const bool isNumber = Text::ToNumber(aText.substr(0U, end), value);
            const bool isValid = isNumber &&
                                 (value >= static_cast<std::int64_t>(std::numeric_limits<T>::min())) &&
                                 (value <= static_cast<std::int64_t>(std::numeric_limits<T>::max()));
            aText.remove_prefix(etl::min(Text::Next(end), aText.size()));
            if (isValid)
            {
                aValue = static_cast<T>(value);
            }
            return isValid;
        }

        [[nodiscard]] bool TakeFlag(etl::string_view& aText, bool& aValue)
        {
            std::uint8_t value = 0U;
            const bool isNumber = TakeNumber(aText, value);
            aValue = value == 1U;
            return isNumber && (value <= 1U);
        }

        [[nodiscard]] bool HasPlace(Control::State aState)
        {
            return (aState == Control::State::ProfileChecking) || (aState == Control::State::ProfileRunning) ||
                   (aState == Control::State::ProfilePaused) || (aState == Control::State::ProfileStopped) || (aState == Control::State::ProfileCompleted);
        }

        [[nodiscard]] bool ParsePoint(const etl::string_view& aLine, HistoryPoint& aPoint)
        {
            etl::string_view rest = aLine;
            const bool hasTime = TakeNumber(rest, aPoint.time);
            const bool hasKilnTemp = TakeNumber(rest, aPoint.kilnTemp);
            const bool hasTargetTemp = TakeNumber(rest, aPoint.targetTemp);
            const bool hasCaseTemp = TakeNumber(rest, aPoint.caseTemp);
            const bool hasCurrent = TakeNumber(rest, aPoint.current);
            const bool hasPower = TakeNumber(rest, aPoint.power);
            const bool isPlace = TakeNumber(rest, aPoint.place);
            const bool isHasPlace = TakeFlag(rest, aPoint.hasPlace);
            const bool isWaiting = TakeFlag(rest, aPoint.isWaiting);
            const bool isLidOpen = TakeFlag(rest, aPoint.isLidOpen);
            return hasTime && hasKilnTemp && hasTargetTemp && hasCaseTemp && hasCurrent && hasPower && isPlace && isHasPlace && isWaiting && isLidOpen;
        }
    }

    HistoryStore::HistoryStore(IFileStore& aStore, HistoryBuffer& aBuffer, Control::Millis anInterval, Log::LogService& aLogger)
        : myStore(aStore),
          myBuffer(aBuffer),
          myLogger(aLogger),
          myInterval(anInterval)
    {
    }

    void HistoryStore::Load()
    {
        etl::array<std::uint32_t, FILE_COUNT> starts{};
        std::uint32_t latest = 0U;

        for (std::uint32_t i = 0U; i < FILE_COUNT; ++i)
        {
            starts.at(i) = PrivGetStart(FILES.at(i));
            if (starts.at(i) > starts.at(latest))
            {
                latest = i;
            }
        }

        // They're used in turn, so the oldest comes after the latest
        std::uint32_t file = latest;
        for (std::uint32_t i = 0U; i < FILE_COUNT; ++i)
        {
            file = Text::Next(file) % FILE_COUNT;
            if (starts.at(file) > 0U)
            {
                PrivLoadFile(FILES.at(file));
            }
        }
        myFile = latest;
    }

    void HistoryStore::Update(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs)
    {
        const Control::Millis elapsed = aSnapshot.totals.time - myTotals.time;

        if (aSnapshot.isValid && (aTimeMs > 0) && (elapsed.count() >= myInterval.count()))
        {
            const double seconds = static_cast<double>(elapsed.count()) / static_cast<double>(MS_PER_SECOND);
            constexpr float MAX_POWER = 100.0F;
            HistoryPoint point;
            point.time = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::milliseconds(aTimeMs)).count());
            point.kilnTemp = ToTenths(aSnapshot.readings.kilnTemp);
            point.targetTemp = ToTenths(aSnapshot.hasTarget ? aSnapshot.targetTemp : 0.0F);
            point.caseTemp = ToTenths(aSnapshot.readings.caseTemp);
            point.hasPlace = HasPlace(aSnapshot.state);
            if (point.hasPlace)
            {
                point.place = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(aSnapshot.profileElapsed).count());
            }
            point.isWaiting = aSnapshot.isWaitingForTemperature;
            point.isLidOpen = !aSnapshot.isLidClosed;
            if (seconds > 0.0)
            {
                const auto power = static_cast<float>((aSnapshot.totals.power - myTotals.power) / seconds);
                point.current = ToTenths(static_cast<float>((aSnapshot.totals.charge - myTotals.charge) / seconds));
                point.power = static_cast<std::uint8_t>(std::lround(etl::clamp(power, 0.0F, MAX_POWER)));
            }
            myTotals = aSnapshot.totals;
            PrivAdd(point);

            constexpr Control::Millis FLUSH_INTERVAL = std::chrono::minutes(5);
            if ((myText.available() < MAX_ROW) || ((aSnapshot.totals.time - myFlushTime).count() >= FLUSH_INTERVAL.count()))
            {
                Flush();
                myFlushTime = aSnapshot.totals.time;
            }
        }
    }

    void HistoryStore::Flush()
    {
        if (myWaitingCount > 0U)
        {
            const bool isFull = (myFileCount > 0U) && (myFileCount >= (myBuffer.max_size() / 2U));
            if (isFull)
            {
                myFile = Text::Next(myFile) % FILE_COUNT;
                myFileCount = 0U;
            }

            const char* const file = FILES.at(myFile);
            const etl::string_view rows(myText);
            const bool isWritten = isFull ? myStore.Write(Folder::State, file, rows) : myStore.Append(Folder::State, file, rows);

            if (!isWritten)
            {
                myLogger.Log(Log::LogLevel::Error, "Storage", "Can't save the history");
            }
            myFileCount = Text::Add(myFileCount, myWaitingCount);
            myWaitingCount = 0U;
            myText.clear();
        }
    }

    bool HistoryStore::Read(std::int64_t aSinceMs, std::size_t aLimit, HistoryPage& aPage) const
    {
        const std::size_t limit = ((aLimit > 0U) && (aLimit < aPage.max_size())) ? aLimit : aPage.max_size();
        bool hasMore = false;
        aPage.clear();

        for (const HistoryPoint& point : myBuffer)
        {
            if ((static_cast<std::int64_t>(point.time) * MS_PER_SECOND) > aSinceMs)
            {
                if (aPage.size() < limit)
                {
                    aPage.push_back(point);
                }
                else
                {
                    hasMore = true;
                }
            }
        }

        return hasMore;
    }

    Control::Millis HistoryStore::GetInterval() const
    {
        return myInterval;
    }

    Control::Millis HistoryStore::GetMaxAge() const
    {
        return myInterval * static_cast<std::int32_t>(myBuffer.max_size());
    }

    std::int64_t HistoryStore::GetLatestTimeMs() const
    {
        return static_cast<std::int64_t>(PrivGetLatest()) * MS_PER_SECOND;
    }

    std::uint32_t HistoryStore::PrivGetLatest() const
    {
        return myBuffer.empty() ? 0U : myBuffer.back().time;
    }

    std::uint32_t HistoryStore::PrivGetStart(const char* aName)
    {
        etl::string<MAX_ROW> line;
        HistoryPoint first;
        std::uint32_t start = 0U;

        if (myStore.GetSize(Folder::State, aName).has_value())
        {
            const bool isRead = myStore.Read(Folder::State, aName, 0U, line);
            const etl::string_view text(line);
            const bool isPoint = ParsePoint(text.substr(0U, etl::min(text.find('\n'), text.size())), first);
            start = (isRead && isPoint) ? first.time : 0U;
        }

        return start;
    }

    void HistoryStore::PrivAdd(const HistoryPoint& aPoint)
    {
        constexpr std::uint32_t MAX_STEP_BACK = 3600U;
        const std::uint32_t latest = PrivGetLatest();

        if ((aPoint.time < latest) && ((latest - aPoint.time) > MAX_STEP_BACK))
        {
            // The clock was wrong before, so those times mean nothing
            myLogger.Log(Log::LogLevel::Warn, "Storage", "The clock went back, so the history starts again");
            myBuffer.clear();
            myText.clear();
            myWaitingCount = 0U;
            myFileCount = 0U;
            for (const char* const file : FILES)
            {
                // Emptied rather than removed, which fails if there's no such file
                if (!myStore.Write(Folder::State, file, etl::string_view()))
                {
                    myLogger.Log(Log::LogLevel::Error, "Storage", "Can't clear {}", file);
                }
            }
        }

        if (aPoint.time > PrivGetLatest())
        {
            myBuffer.push(aPoint);
            AppendNumber(myText, static_cast<std::int64_t>(aPoint.time), ",");
            AppendNumber(myText, static_cast<std::int64_t>(aPoint.kilnTemp), ",");
            AppendNumber(myText, static_cast<std::int64_t>(aPoint.targetTemp), ",");
            AppendNumber(myText, static_cast<std::int64_t>(aPoint.caseTemp), ",");
            AppendNumber(myText, static_cast<std::int64_t>(aPoint.current), ",");
            AppendNumber(myText, static_cast<std::int64_t>(aPoint.power), ",");
            AppendNumber(myText, static_cast<std::int64_t>(aPoint.place), ",");
            (void)myText.append(aPoint.hasPlace ? "1," : "0,");
            (void)myText.append(aPoint.isWaiting ? "1," : "0,");
            (void)myText.append(aPoint.isLidOpen ? "1\n" : "0\n");
            myWaitingCount = Text::Next(myWaitingCount);
        }
    }

    void HistoryStore::PrivLoadFile(const etl::string_view& aName)
    {
        const std::uint32_t size = myStore.GetSize(Folder::State, aName).value_or(0U);
        std::uint32_t offset = 0U;
        bool isReading = true;
        myFileCount = 0U;

        while (isReading && (offset < size))
        {
            isReading = myStore.Read(Folder::State, aName, offset, myText);
            const etl::string_view text(myText);
            const std::size_t end = text.rfind('\n');
            if (isReading && (end < text.size()))
            {
                // Whole lines only. The next read starts after the last of them
                etl::string_view lines = text.substr(0U, Text::Next(end));
                offset = Text::Add(offset, static_cast<std::uint32_t>(lines.size()));
                while (!lines.empty())
                {
                    const std::size_t length = etl::min(lines.find('\n'), lines.size());
                    HistoryPoint point;
                    const bool isPoint = ParsePoint(lines.substr(0U, length), point);
                    const bool isNewer = point.time > PrivGetLatest();
                    if (isPoint && isNewer)
                    {
                        myBuffer.push(point);
                        myFileCount = Text::Next(myFileCount);
                    }
                    lines.remove_prefix(etl::min(Text::Next(length), lines.size()));
                }
            }
            else
            {
                isReading = false;
            }
        }
        myText.clear();
    }
}
