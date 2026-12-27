#pragma once

#include "Storage/IFileStore.hpp"

#include <filesystem>
#include <string>

namespace Simulator
{
    /// Keeps files in ordinary folders. Logs and state are deleted at the end unless a data folder is given
    class SimulatorFileStore : public HeatTreatFurnace::Storage::IFileStore
    {
    public:
        /// @param aDataDir Folder for logs and state, or empty for a temporary one
        SimulatorFileStore(std::filesystem::path aProgramsDir, const std::string& aDataDir);
        ~SimulatorFileStore() override;

        std::optional<uint32_t> GetSize(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName) override;
        bool Read(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName, uint32_t anOffset, etl::istring& aText) override;
        bool Write(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName, etl::string_view aText) override;
        bool Append(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName, etl::string_view aText) override;
        bool Remove(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName) override;
        void List(HeatTreatFurnace::Storage::Folder aFolder, HeatTreatFurnace::Storage::FileList& aList) override;
        HeatTreatFurnace::Storage::Space GetSpace() override;

    private:
        [[nodiscard]] std::filesystem::path PrivGetFolder(HeatTreatFurnace::Storage::Folder aFolder) const;
        [[nodiscard]] std::filesystem::path PrivGetPath(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName) const;

        std::filesystem::path myProgramsDir;
        std::filesystem::path myDataDir;
        bool myIsTemporary;
    };
}
