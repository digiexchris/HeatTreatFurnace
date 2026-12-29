#include "Storage/LogStore.hpp"

#include "Text/Counting.hpp"
#include "Text/Fields.hpp"

#include <cstddef>

#include <etl/algorithm.h>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        /// LittleFS wears out faster when it's nearly full
        constexpr std::uint64_t FREE_SHARE = 4U;
        constexpr const char* EXTENSION = ".csv";
    }

    LogStore::LogStore(IFileStore& aStore, Log::LogService& aLogger)
        : myStore(aStore),
          myLogger(aLogger)
    {
    }

    void LogStore::SetLimit(std::uint32_t aLimit)
    {
        constexpr std::uint32_t MIN_LIMIT = 1U;
        constexpr std::uint32_t MAX_LIMIT = static_cast<std::uint32_t>(MAX_FILES) - 1U;
        myLimit = etl::clamp(aLimit, MIN_LIMIT, MAX_LIMIT);
    }

    void LogStore::UpdateList()
    {
        myStore.List(Folder::Logs, myFiles);
        etl::reverse(myFiles.begin(), myFiles.end());
    }

    const FileList& LogStore::GetList() const&
    {
        return myFiles;
    }

    std::uint32_t LogStore::GetNextNumber()
    {
        constexpr std::size_t DIGITS = 5U;
        std::uint32_t highest = 0U;
        myStore.List(Folder::Logs, myFiles);
        for (const FileInfo& file : myFiles)
        {
            const etl::string_view name(file.name);
            std::int64_t number = 0;
            const bool isNumber = Text::ToNumber(name.substr(0U, DIGITS), number);
            const std::size_t end = name.find('_');
            const bool isNumbered = isNumber && (end == DIGITS) && (number > 0);
            highest = isNumbered ? etl::max(highest, static_cast<std::uint32_t>(number)) : highest;
        }
        return Text::Next(highest);
    }

    void LogStore::GetStart(const etl::string_view& aName, const FurnaceClock& aClock, LogTime& aTime)
    {
        // Its first row, after the names of the columns, starts with the time if it was known, then the clock seconds
        etl::string<256> text;
        aTime.clear();
        if (Read(aName, 0U, text))
        {
            etl::string_view row(text);
            row.remove_prefix(etl::min(Text::Next(row.find('\n')), row.size()));
            const etl::string_view time = row.substr(0U, etl::min(row.find(','), row.size()));
            row.remove_prefix(etl::min(Text::Next(time.size()), row.size()));
            std::int64_t seconds = 0;
            const bool isNumber = Text::ToNumber(row.substr(0U, etl::min(row.find(','), row.size())), seconds);
            const bool isClock = isNumber && (seconds >= 0) && (seconds <= static_cast<std::int64_t>(UINT32_MAX));
            const std::int64_t start = isClock ? aClock.ToTimeMs(static_cast<std::uint32_t>(seconds)) : 0;

            if (start != 0)
            {
                Text::AppendTime(aTime, start);
            }
            else if (time.size() <= aTime.max_size())
            {
                aTime.assign(time.begin(), time.end());
            }
            else
            {
                // Not a log
            }
        }
    }

    std::optional<std::uint32_t> LogStore::GetSize(const etl::string_view& aName)
    {
        std::optional<std::uint32_t> size;
        if (PrivIsName(aName))
        {
            size = myStore.GetSize(Folder::Logs, aName);
        }
        return size;
    }

    bool LogStore::Read(const etl::string_view& aName, std::uint32_t anOffset, etl::istring& aText)
    {
        bool isRead = false;
        if (PrivIsName(aName))
        {
            isRead = myStore.Read(Folder::Logs, aName, anOffset, aText);
        }
        return isRead;
    }

    bool LogStore::Append(const etl::string_view& aName, const etl::string_view& someRows, const etl::string_view& aKeptName)
    {
        const bool isNew = !myStore.GetSize(Folder::Logs, aName).has_value();
        PrivMakeRoom(aName, aKeptName, isNew);
        return myStore.Append(Folder::Logs, aName, someRows);
    }

    bool LogStore::PrivIsName(const etl::string_view& aName)
    {
        // Names come from the network, so keep them inside the folder
        const bool isLog = aName.ends_with(EXTENSION);
        const bool isHidden = aName.starts_with('.');
        const bool hasFolder = aName.find_first_of("/\\") < aName.size();
        return isLog && (!isHidden) && (!hasFolder) && (aName.size() <= MAX_FILE_NAME);
    }

    void LogStore::PrivMakeRoom(const etl::string_view& aName, const etl::string_view& aKeptName, bool anIsNew)
    {
        myStore.List(Folder::Logs, myFiles);
        const auto newCount = static_cast<std::size_t>(anIsNew ? 1U : 0U);
        const std::size_t limit = Text::Subtract(static_cast<std::size_t>(myLimit), newCount);
        bool canRemove = true;

        while (canRemove && (myFiles.size() > limit))
        {
            canRemove = PrivRemoveOldest(aName, aKeptName);
        }

        Space space = myStore.GetSpace();
        while (canRemove && (space.free < (space.total / FREE_SHARE)))
        {
            canRemove = PrivRemoveOldest(aName, aKeptName);
            space = myStore.GetSpace();
        }
    }

    bool LogStore::PrivRemoveOldest(const etl::string_view& aName, const etl::string_view& aKeptName)
    {
        // Names start with a number that goes up, so the first is the oldest
        std::uint32_t oldest = 0U;
        bool isFound = false;
        while ((!isFound) && (oldest < myFiles.size()))
        {
            const etl::string_view name(myFiles.at(oldest).name);
            const bool isNew = name == aName;
            const bool isKept = name == aKeptName;
            isFound = (!isNew) && (!isKept);
            oldest = isFound ? oldest : Text::Next(oldest);
        }

        if (isFound)
        {
            const char* const name = myFiles.at(oldest).name.c_str();
            const bool isRemoved = myStore.Remove(Folder::Logs, name);
            myLogger.Log(Log::LogLevel::Info, "Storage", isRemoved ? "Deleted the oldest run log, {}" : "Can't delete the oldest run log, {}", name);
            (void)myFiles.erase(etl::next(myFiles.begin(), static_cast<std::ptrdiff_t>(oldest)));
        }

        return isFound;
    }
}
