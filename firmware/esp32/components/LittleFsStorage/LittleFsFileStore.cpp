#include "LittleFsFileStore.hpp"

#include <esp_littlefs.h>
#include <esp_partition.h>
#include <esp_vfs.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <dirent.h>
#include <fcntl.h>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

namespace Esp32
{
    using HeatTreatFurnace::Log::LogLevel;
    using HeatTreatFurnace::Storage::FileInfo;
    using HeatTreatFurnace::Storage::FileList;
    using HeatTreatFurnace::Storage::Folder;
    using HeatTreatFurnace::Storage::MAX_FILE_NAME;
    using HeatTreatFurnace::Storage::Space;

    namespace
    {
        constexpr const char* DOMAIN = "Storage";
        constexpr const char* PARTITION = "storage";
        constexpr const char* ROOT = "/storage";
        constexpr const char* TEMPORARY = ".tmp"; ///< Ends the name of a file that's still being written

        constexpr std::int32_t LONGEST_NAME = static_cast<std::int32_t>(MAX_FILE_NAME) + static_cast<std::int32_t>(etl::string_view(TEMPORARY).size());
        static_assert(LONGEST_NAME < CONFIG_LITTLEFS_OBJ_NAME_LEN);

        constexpr std::uint32_t WRITE = static_cast<std::uint32_t>(O_WRONLY) | static_cast<std::uint32_t>(O_CREAT);
        constexpr std::uint32_t REPLACE = WRITE | static_cast<std::uint32_t>(O_TRUNC);
        constexpr std::uint32_t EXTEND = WRITE | static_cast<std::uint32_t>(O_APPEND);
        constexpr std::int32_t ANYONE = 0x1FF; ///< LittleFS keeps no permissions, so it ignores this

        using Path = etl::string<MAX_FILE_NAME + 32U>;

        const char* GetFolder(Folder aFolder)
        {
            switch (aFolder)
            {
            case Folder::Profiles:
                return "/storage/profiles";
            case Folder::Logs:
                return "/storage/logs";
            case Folder::State:
            default:
                return "/storage/state";
            }
        }

        Path GetPath(Folder aFolder, const etl::string_view& aName)
        {
            Path path(GetFolder(aFolder));
            path += '/';
            static_cast<void>(path.append(aName.data(), aName.size()));
            return path;
        }

        bool IsTemporary(const etl::string_view& aName)
        {
            return aName.ends_with(TEMPORARY);
        }

        /// Returns a negative number if it can't be opened
        std::int32_t Open(const Path& aPath, std::uint32_t someFlags)
        {
            return esp_vfs_open(_REENT, aPath.c_str(), static_cast<int>(someFlags), static_cast<int>(ANYONE));
        }

        /// Write everything and close the file. LittleFS commits it to flash when it's closed
        bool WriteAndClose(std::int32_t aFile, etl::string_view aText)
        {
            bool isWritten = true;
            while (isWritten && !aText.empty())
            {
                const ssize_t count = write(static_cast<int>(aFile), aText.data(), aText.size());
                isWritten = count > 0;
                if (isWritten)
                {
                    aText.remove_prefix(static_cast<std::size_t>(count));
                }
            }
            const bool isClosed = close(static_cast<int>(aFile)) == 0;
            return isClosed && isWritten;
        }

        /// LittleFS keeps its description in the first two blocks, so they're only blank on a partition it has never used
        bool IsBlank(const esp_partition_t& aPartition)
        {
            constexpr std::uint32_t STEPS = 32U; // Of 256 bytes, which is two blocks of 4 KB
            std::array<std::uint8_t, 256U> bytes{};
            bool isBlank = true;
            for (std::uint32_t step = 0U; step < STEPS; ++step)
            {
                const esp_err_t error = esp_partition_read(&aPartition, static_cast<std::size_t>(step) * bytes.size(), bytes.data(), bytes.size());
                const bool isErased = std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t aByte) { return aByte == 0xFFU; });
                isBlank = isBlank && (error == ESP_OK) && isErased;
            }
            return isBlank;
        }

        /// Returns false at the end of the folder
        bool ReadNext(DIR& aDirectory, dirent& anEntry)
        {
            dirent* found = nullptr;
            const std::int32_t error = readdir_r(&aDirectory, &anEntry, &found);
            return (error == 0) && (found != nullptr);
        }

        /// The list stays in order of name. When it's full, the last names are left out
        void AddInOrder(FileList& aList, const etl::string_view& aName, std::uint32_t aSize)
        {
            const auto count = static_cast<std::uint32_t>(aList.size());
            std::uint32_t place = count; // Of the first name that comes after this one
            for (std::uint32_t i = 0U; i < count; ++i)
            {
                const bool isAfter = etl::string_view(aList[i].name) > aName;
                if ((place == count) && isAfter)
                {
                    place = i;
                }
            }
            if (aList.full())
            {
                if (place == count)
                {
                    return;
                }
                aList.pop_back();
            }
            FileInfo file;
            file.name.assign(aName.data(), aName.size());
            file.size = aSize;
            static_cast<void>(aList.insert(std::next(aList.begin(), static_cast<std::ptrdiff_t>(place)), file));
        }

        /// Returns an empty path if there are none
        Path FindTemporaryFile(Folder aFolder)
        {
            Path path;
            DIR* const directory = opendir(GetFolder(aFolder));
            if (directory == nullptr)
            {
                return path;
            }
            dirent entry{};
            while (path.empty() && ReadNext(*directory, entry))
            {
                const etl::string_view name(std::data(entry.d_name));
                if (IsTemporary(name))
                {
                    path = GetPath(aFolder, name);
                }
            }
            static_cast<void>(closedir(directory));
            return path;
        }

        /// Files that were being written when the power failed. The ones they would have replaced are still there
        void RemoveTemporaryFiles(Folder aFolder)
        {
            // One at a time, because a list of them would need too much of the stack
            Path path = FindTemporaryFile(aFolder);
            bool isRemoved = true;
            while (isRemoved && (!path.empty()))
            {
                isRemoved = unlink(path.c_str()) == 0;
                path = FindTemporaryFile(aFolder);
            }
        }
    }

    LittleFsFileStore::LittleFsFileStore(HeatTreatFurnace::Log::LogService& aLogger) :
        IFileStore(), myLogger(aLogger)
    {
    }

    LittleFsFileStore::~LittleFsFileStore()
    {
        if (myIsMounted)
        {
            static_cast<void>(esp_vfs_littlefs_unregister(PARTITION));
        }
    }

    bool LittleFsFileStore::Mount()
    {
        const esp_partition_t* const partition =
            esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
        if (partition == nullptr)
        {
            myLogger.Log(LogLevel::Error, DOMAIN, "There is no storage partition");
            return false;
        }

        esp_vfs_littlefs_conf_t config{};
        config.base_path = ROOT;
        config.partition_label = PARTITION;
        config.format_if_mount_failed = IsBlank(*partition);
        if (config.format_if_mount_failed)
        {
            myLogger.Log(LogLevel::Info, DOMAIN, "New storage. LittleFS will report an error, then format it");
        }
        const esp_err_t error = esp_vfs_littlefs_register(&config);
        if (error != ESP_OK)
        {
            myLogger.Log(LogLevel::Error, DOMAIN, "Storage can't be read ({}). Nothing will be saved", esp_err_to_name(error));
            return false;
        }

        myIsMounted = true;
        for (const Folder folder : {Folder::Profiles, Folder::Logs, Folder::State})
        {
            static_cast<void>(mkdir(GetFolder(folder), static_cast<mode_t>(ANYONE))); // Fails harmlessly if it's already there
            RemoveTemporaryFiles(folder);
        }
        return true;
    }

    std::optional<std::uint32_t> LittleFsFileStore::GetSize(Folder aFolder, etl::string_view aName)
    {
        if (aName.size() > MAX_FILE_NAME)
        {
            return std::nullopt;
        }
        struct stat info{};
        const bool isFound = stat(GetPath(aFolder, aName).c_str(), &info) == 0;
        const bool isFile = (info.st_mode & static_cast<mode_t>(S_IFMT)) == static_cast<mode_t>(S_IFREG);
        if ((!isFound) || (!isFile))
        {
            return std::nullopt;
        }
        return static_cast<std::uint32_t>(info.st_size);
    }

    bool LittleFsFileStore::Read(Folder aFolder, etl::string_view aName, std::uint32_t anOffset, etl::istring& aText)
    {
        aText.clear();
        if (aName.size() > MAX_FILE_NAME)
        {
            return false;
        }
        const std::int32_t file = Open(GetPath(aFolder, aName), static_cast<std::uint32_t>(O_RDONLY));
        if (file < 0)
        {
            return false;
        }
        aText.initialize_free_space();
        const ssize_t count = pread(static_cast<int>(file), aText.data(), aText.capacity(), static_cast<off_t>(anOffset));
        const bool isRead = count >= 0;
        aText.uninitialized_resize(isRead ? static_cast<std::size_t>(count) : 0U);
        static_cast<void>(close(static_cast<int>(file)));
        return isRead;
    }

    bool LittleFsFileStore::Write(Folder aFolder, etl::string_view aName, etl::string_view aText)
    {
        if (aName.size() > MAX_FILE_NAME)
        {
            return false;
        }
        const Path path = GetPath(aFolder, aName);
        Path temporary = path;
        static_cast<void>(temporary.append(TEMPORARY));

        const std::int32_t file = Open(temporary, REPLACE);
        if (file < 0)
        {
            return false;
        }
        bool isSaved = WriteAndClose(file, aText);
        if (isSaved)
        {
            // LittleFS renames in one step, so a power cut leaves either the old file or the new one
            isSaved = esp_vfs_rename(_REENT, temporary.c_str(), path.c_str()) == 0;
        }
        if (!isSaved)
        {
            static_cast<void>(unlink(temporary.c_str()));
        }
        return isSaved;
    }

    bool LittleFsFileStore::Append(Folder aFolder, etl::string_view aName, etl::string_view aText)
    {
        if (aName.size() > MAX_FILE_NAME)
        {
            return false;
        }
        const std::int32_t file = Open(GetPath(aFolder, aName), EXTEND);
        if (file < 0)
        {
            return false;
        }
        return WriteAndClose(file, aText);
    }

    bool LittleFsFileStore::Remove(Folder aFolder, etl::string_view aName)
    {
        if (aName.size() > MAX_FILE_NAME)
        {
            return false;
        }
        return unlink(GetPath(aFolder, aName).c_str()) == 0;
    }

    void LittleFsFileStore::List(Folder aFolder, HeatTreatFurnace::Storage::FileList& aList)
    {
        aList.clear();
        DIR* const directory = opendir(GetFolder(aFolder));
        if (directory == nullptr)
        {
            return;
        }
        dirent entry{};
        while (ReadNext(*directory, entry))
        {
            const etl::string_view name(std::data(entry.d_name));
            const bool isFile = static_cast<std::uint32_t>(entry.d_type) == static_cast<std::uint32_t>(DT_REG);
            const bool isUnfinished = IsTemporary(name);
            if (isFile && (name.size() <= MAX_FILE_NAME) && (!isUnfinished))
            {
                AddInOrder(aList, name, GetSize(aFolder, name).value_or(0U));
            }
        }
        static_cast<void>(closedir(directory));
    }

    Space LittleFsFileStore::GetSpace()
    {
        Space space;
        if (myIsMounted)
        {
            std::size_t total = 0U;
            std::size_t used = 0U;
            const esp_err_t error = esp_littlefs_info(PARTITION, &total, &used);
            if ((error == ESP_OK) && (used <= total))
            {
                space.total = static_cast<std::uint64_t>(total);
                space.free = static_cast<std::uint64_t>(total - used);
            }
        }
        return space;
    }
}
