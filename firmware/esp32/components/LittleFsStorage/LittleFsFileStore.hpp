#pragma once

#include "Storage/IFileStore.hpp"

namespace Esp32
{
    /// Keeps the library's files on the flash partition called "storage"
    class LittleFsFileStore : public HeatTreatFurnace::Storage::IFileStore
    {
    public:
        LittleFsFileStore() = default;
        ~LittleFsFileStore() override;

        /**
         * @brief Call before anything else. Until it succeeds there are no files, and every write fails
         *
         * Formats the partition only if it has never been used. A damaged one is left alone, so its files can still be
         * recovered.
         */
        [[nodiscard]] bool Mount();

        std::optional<std::uint32_t> GetSize(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName) override;
        bool Read(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName, std::uint32_t anOffset, etl::istring& aText) override;
        bool Write(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName, etl::string_view aText) override;
        bool Append(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName, etl::string_view aText) override;
        bool Remove(HeatTreatFurnace::Storage::Folder aFolder, etl::string_view aName) override;
        void List(HeatTreatFurnace::Storage::Folder aFolder, HeatTreatFurnace::Storage::FileList& aList) override;
        HeatTreatFurnace::Storage::Space GetSpace() override;

    private:
        bool myIsMounted = false;
    };
}
