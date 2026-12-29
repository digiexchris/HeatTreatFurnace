#ifndef HEATTREATFURNACE_TEST_MEMORY_FILE_STORE_HPP
#define HEATTREATFURNACE_TEST_MEMORY_FILE_STORE_HPP

#include "Storage/IFileStore.hpp"

#include <map>
#include <string>
#include <utility>

namespace HeatTreatFurnace::Test
{
    using Storage::Folder;

    /// Files in memory, which can fill up or stop working
    class MemoryFileStore : public Storage::IFileStore
    {
    public:
        std::map<std::pair<Folder, std::string>, std::string> files;
        std::uint64_t capacity = 1000000U;
        bool isWorking = true;
        std::map<std::string, int> writes; ///< Number of writes and appends to each file

        std::optional<std::uint32_t> GetSize(Folder aFolder, etl::string_view aName) override
        {
            const auto file = files.find(Key(aFolder, aName));
            return file == files.end() ? std::nullopt : std::optional(static_cast<std::uint32_t>(file->second.size()));
        }

        bool Read(Folder aFolder, etl::string_view aName, std::uint32_t anOffset, etl::istring& aText) override
        {
            const auto file = files.find(Key(aFolder, aName));
            if (file == files.end() || anOffset > file->second.size())
            {
                return false;
            }
            const std::string part = file->second.substr(anOffset, aText.capacity());
            aText.assign(part.data(), part.size());
            return true;
        }

        bool Write(Folder aFolder, etl::string_view aName, etl::string_view aText) override
        {
            return Store(aFolder, aName, std::string(aText.data(), aText.size()));
        }

        bool Append(Folder aFolder, etl::string_view aName, etl::string_view aText) override
        {
            const auto file = files.find(Key(aFolder, aName));
            const std::string before = file == files.end() ? "" : file->second;
            return Store(aFolder, aName, before + std::string(aText.data(), aText.size()));
        }

        bool Remove(Folder aFolder, etl::string_view aName) override
        {
            return isWorking && (files.erase(Key(aFolder, aName)) > 0);
        }

        void List(Folder aFolder, Storage::FileList& aList) override
        {
            aList.clear();
            for (const auto& [key, text] : files)
            {
                if (key.first == aFolder && !aList.full())
                {
                    aList.push_back(Storage::FileInfo{key.second.c_str(), static_cast<std::uint32_t>(text.size())});
                }
            }
        }

        Storage::Space GetSpace() override
        {
            std::uint64_t used = 0;
            for (const auto& [key, text] : files)
            {
                used += text.size();
            }
            return {capacity, capacity - std::min(used, capacity)};
        }

        std::string& At(Folder aFolder, const std::string& aName) { return files.at({aFolder, aName}); }
        [[nodiscard]] bool Has(Folder aFolder, const std::string& aName) const { return files.count({aFolder, aName}) > 0U; }

    private:
        static std::pair<Folder, std::string> Key(Folder aFolder, etl::string_view aName)
        {
            return {aFolder, std::string(aName.data(), aName.size())};
        }

        bool Store(Folder aFolder, etl::string_view aName, std::string aText)
        {
            if (isWorking)
            {
                files[Key(aFolder, aName)] = std::move(aText);
                ++writes[std::string(aName.data(), aName.size())];
            }
            return isWorking;
        }
    };
}

#endif
