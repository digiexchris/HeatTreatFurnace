#include "SimulatorFileStore.hpp"

#include "SimulatorConfig.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <utility>
#include <vector>

namespace Simulator
{
    using HeatTreatFurnace::Storage::FileInfo;
    using HeatTreatFurnace::Storage::FileList;
    using HeatTreatFurnace::Storage::Folder;
    using HeatTreatFurnace::Storage::Space;
    namespace fs = std::filesystem;

    SimulatorFileStore::SimulatorFileStore(fs::path aProfilesDir, const std::string& aDataDir)
        : myProfilesDir(std::move(aProfilesDir))
        , myDataDir(aDataDir)
        , myIsTemporary(aDataDir.empty())
    {
        if (myIsTemporary)
        {
            const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
            myDataDir = fs::temp_directory_path() / ("furnace-simulator-" + std::to_string(id));
        }
        std::error_code error;
        fs::create_directories(PrivGetFolder(Folder::Logs), error);
        fs::create_directories(PrivGetFolder(Folder::State), error);
    }

    SimulatorFileStore::~SimulatorFileStore()
    {
        if (myIsTemporary)
        {
            std::error_code error;
            fs::remove_all(myDataDir, error);
        }
    }

    std::optional<uint32_t> SimulatorFileStore::GetSize(Folder aFolder, etl::string_view aName)
    {
        std::error_code error;
        const auto size = fs::file_size(PrivGetPath(aFolder, aName), error);
        return error ? std::nullopt : std::optional(static_cast<uint32_t>(size));
    }

    bool SimulatorFileStore::Read(Folder aFolder, etl::string_view aName, uint32_t anOffset, etl::istring& aText)
    {
        std::ifstream file(PrivGetPath(aFolder, aName), std::ios::binary);
        file.seekg(anOffset);
        if (!file)
        {
            return false;
        }
        std::string text(aText.capacity(), '\0');
        file.read(text.data(), static_cast<std::streamsize>(text.size()));
        aText.assign(text.data(), static_cast<size_t>(file.gcount()));
        return true;
    }

    bool SimulatorFileStore::Write(Folder aFolder, etl::string_view aName, etl::string_view aText)
    {
        // Replace the file in one step, so a crash can't leave half of it
        const fs::path path = PrivGetPath(aFolder, aName);
        const fs::path temporary = path.string() + ".tmp";
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            file.write(aText.data(), static_cast<std::streamsize>(aText.size()));
            if (!file.flush())
            {
                return false;
            }
        }
        std::error_code error;
        fs::rename(temporary, path, error);
        return !error;
    }

    bool SimulatorFileStore::Append(Folder aFolder, etl::string_view aName, etl::string_view aText)
    {
        std::ofstream file(PrivGetPath(aFolder, aName), std::ios::binary | std::ios::app);
        file.write(aText.data(), static_cast<std::streamsize>(aText.size()));
        return static_cast<bool>(file.flush());
    }

    bool SimulatorFileStore::Remove(Folder aFolder, etl::string_view aName)
    {
        std::error_code error;
        return fs::remove(PrivGetPath(aFolder, aName), error);
    }

    void SimulatorFileStore::List(Folder aFolder, FileList& aList)
    {
        std::vector<std::pair<std::string, uint32_t>> files;
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(PrivGetFolder(aFolder), error))
        {
            const std::string name = entry.path().filename().string();
            if (entry.is_regular_file(error) && name.size() <= HeatTreatFurnace::Storage::MAX_FILE_NAME)
            {
                files.emplace_back(name, static_cast<uint32_t>(entry.file_size(error)));
            }
        }
        std::sort(files.begin(), files.end());

        aList.clear();
        for (const auto& [name, size] : files)
        {
            if (!aList.full())
            {
                aList.push_back(FileInfo{name.c_str(), size});
            }
        }
    }

    Space SimulatorFileStore::GetSpace()
    {
        // As much as the ESP32 has, so that old logs get deleted here too
        uint64_t used = 0;
        std::error_code error;
        for (const Folder folder : {Folder::Profiles, Folder::Logs, Folder::State})
        {
            for (const auto& entry : fs::directory_iterator(PrivGetFolder(folder), error))
            {
                used += entry.is_regular_file(error) ? entry.file_size(error) : 0U;
            }
        }
        return Space{Config::STORAGE_SIZE, Config::STORAGE_SIZE - std::min(used, Config::STORAGE_SIZE)};
    }

    fs::path SimulatorFileStore::PrivGetFolder(Folder aFolder) const
    {
        switch (aFolder)
        {
        case Folder::Profiles:
            return myProfilesDir;
        case Folder::Logs:
            return myDataDir / "logs";
        case Folder::State:
        default:
            return myDataDir / "state";
        }
    }

    fs::path SimulatorFileStore::PrivGetPath(Folder aFolder, etl::string_view aName) const
    {
        return PrivGetFolder(aFolder) / std::string(aName.data(), aName.size());
    }
}
