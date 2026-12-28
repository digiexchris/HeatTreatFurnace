#include "LittleFsFileStore.hpp"

#include <esp_littlefs.h>
#include <esp_log.h>
#include <esp_partition.h>

#include <algorithm>
#include <array>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Esp32
{
    using HeatTreatFurnace::Storage::FileInfo;
    using HeatTreatFurnace::Storage::FileList;
    using HeatTreatFurnace::Storage::Folder;
    using HeatTreatFurnace::Storage::MAX_FILE_NAME;
    using HeatTreatFurnace::Storage::Space;

    namespace
    {
        constexpr const char* TAG = "storage";
        constexpr const char* PARTITION = "storage";
        constexpr const char* ROOT = "/storage";
        constexpr etl::string_view TEMPORARY = ".tmp"; ///< Ends the name of a file that's still being written

        static_assert(CONFIG_LITTLEFS_OBJ_NAME_LEN > MAX_FILE_NAME + TEMPORARY.size());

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
            path.append(aName.data(), aName.size());
            return path;
        }

        bool IsTemporary(const etl::string_view& aName)
        {
            return aName.ends_with(TEMPORARY);
        }

        /// Write everything and close the file. LittleFS commits it to flash when it's closed
        bool WriteAndClose(int aFile, etl::string_view aText)
        {
            bool isWritten = true;
            while (isWritten && !aText.empty())
            {
                const ssize_t count = write(aFile, aText.data(), aText.size());
                isWritten = count > 0;
                if (isWritten)
                {
                    aText.remove_prefix(static_cast<std::size_t>(count));
                }
            }
            return (close(aFile) == 0) && isWritten;
        }

        /// LittleFS keeps its description in the first two blocks, so they're only blank on a partition it has never used
        bool IsBlank(const esp_partition_t& aPartition)
        {
            constexpr std::size_t STEP = 256U;
            const std::size_t end = 2U * aPartition.erase_size;
            std::array<std::uint8_t, STEP> bytes{};
            for (std::size_t offset = 0U; offset < end; offset += STEP)
            {
                if (esp_partition_read(&aPartition, offset, bytes.data(), bytes.size()) != ESP_OK ||
                    !std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t aByte) { return aByte == 0xFFU; }))
                {
                    return false;
                }
            }
            return true;
        }

        /// Files that were being written when the power failed. The ones they would have replaced are still there
        void RemoveTemporaryFiles(Folder aFolder)
        {
            DIR* const directory = opendir(GetFolder(aFolder));
            if (directory == nullptr)
            {
                return;
            }
            etl::vector<Path, 8U> leftovers;
            const dirent* entry = readdir(directory);
            while (entry != nullptr && !leftovers.full())
            {
                if (IsTemporary(entry->d_name))
                {
                    leftovers.push_back(GetPath(aFolder, entry->d_name));
                }
                entry = readdir(directory);
            }
            closedir(directory);
            for (const Path& path : leftovers)
            {
                unlink(path.c_str());
            }
        }
    }

    LittleFsFileStore::~LittleFsFileStore()
    {
        if (myIsMounted)
        {
            esp_vfs_littlefs_unregister(PARTITION);
        }
    }

    bool LittleFsFileStore::Mount()
    {
        const esp_partition_t* const partition =
            esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
        if (partition == nullptr)
        {
            ESP_LOGE(TAG, "There is no storage partition");
            return false;
        }

        esp_vfs_littlefs_conf_t config{};
        config.base_path = ROOT;
        config.partition_label = PARTITION;
        config.format_if_mount_failed = IsBlank(*partition);
        if (config.format_if_mount_failed)
        {
            ESP_LOGI(TAG, "New storage. LittleFS will report an error, then format it");
        }
        const esp_err_t error = esp_vfs_littlefs_register(&config);
        if (error != ESP_OK)
        {
            ESP_LOGE(TAG, "Storage can't be read (%s). Nothing will be saved", esp_err_to_name(error));
            return false;
        }

        myIsMounted = true;
        for (const Folder folder : {Folder::Profiles, Folder::Logs, Folder::State})
        {
            mkdir(GetFolder(folder), 0777); // Fails harmlessly if it's already there
            RemoveTemporaryFiles(folder);
        }
        return true;
    }

    std::optional<std::uint32_t> LittleFsFileStore::GetSize(Folder aFolder, etl::string_view aName)
    {
        struct stat info{};
        if (aName.size() > MAX_FILE_NAME || stat(GetPath(aFolder, aName).c_str(), &info) != 0 || !S_ISREG(info.st_mode))
        {
            return std::nullopt;
        }
        return static_cast<std::uint32_t>(info.st_size);
    }

    bool LittleFsFileStore::Read(Folder aFolder, etl::string_view aName, std::uint32_t anOffset, etl::istring& aText)
    {
        aText.clear();
        const int file = (aName.size() > MAX_FILE_NAME) ? -1 : open(GetPath(aFolder, aName).c_str(), O_RDONLY);
        if (file < 0)
        {
            return false;
        }
        bool isRead = lseek(file, static_cast<off_t>(anOffset), SEEK_SET) >= 0;
        if (isRead)
        {
            aText.initialize_free_space();
            const ssize_t count = read(file, aText.data(), aText.capacity());
            isRead = count >= 0;
            aText.uninitialized_resize(isRead ? static_cast<std::size_t>(count) : 0U);
        }
        close(file);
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
        temporary.append(TEMPORARY.data(), TEMPORARY.size());

        const int file = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (file < 0)
        {
            return false;
        }
        // LittleFS renames in one step, so a power cut leaves either the old file or the new one
        if (!WriteAndClose(file, aText) || rename(temporary.c_str(), path.c_str()) != 0)
        {
            unlink(temporary.c_str());
            return false;
        }
        return true;
    }

    bool LittleFsFileStore::Append(Folder aFolder, etl::string_view aName, etl::string_view aText)
    {
        const int file =
            (aName.size() > MAX_FILE_NAME) ? -1 : open(GetPath(aFolder, aName).c_str(), O_WRONLY | O_CREAT | O_APPEND, 0666);
        return (file >= 0) && WriteAndClose(file, aText);
    }

    bool LittleFsFileStore::Remove(Folder aFolder, etl::string_view aName)
    {
        return (aName.size() <= MAX_FILE_NAME) && (unlink(GetPath(aFolder, aName).c_str()) == 0);
    }

    void LittleFsFileStore::List(Folder aFolder, FileList& aList)
    {
        aList.clear();
        DIR* const directory = opendir(GetFolder(aFolder));
        if (directory == nullptr)
        {
            return;
        }
        for (const dirent* entry = readdir(directory); entry != nullptr; entry = readdir(directory))
        {
            const etl::string_view name(entry->d_name);
            if (entry->d_type != DT_REG || name.size() > MAX_FILE_NAME || IsTemporary(name))
            {
                continue;
            }
            const auto place = std::lower_bound(aList.begin(), aList.end(), name, [](const FileInfo& aFile, const etl::string_view& aName) {
                return etl::string_view(aFile.name) < aName;
            });
            if (aList.full())
            {
                if (place == aList.end())
                {
                    continue;
                }
                aList.pop_back();
            }
            aList.insert(place, FileInfo{entry->d_name, GetSize(aFolder, name).value_or(0U)});
        }
        closedir(directory);
    }

    Space LittleFsFileStore::GetSpace()
    {
        std::size_t total = 0U;
        std::size_t used = 0U;
        if (!myIsMounted || esp_littlefs_info(PARTITION, &total, &used) != ESP_OK)
        {
            return Space{};
        }
        return Space{total, total - std::min(used, total)};
    }
}
