#include "Storage/LogStore.hpp"

#include "Text/Counting.hpp"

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
        // Names start with the date, so the first is the oldest
        std::uint32_t oldest = 0U;
        bool isFound = false;
        while ((!isFound) && (oldest < myFiles.size()))
        {
            const etl::string_view name(myFiles.at(oldest).name);
            isFound = (name != aName) && (name != aKeptName);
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
