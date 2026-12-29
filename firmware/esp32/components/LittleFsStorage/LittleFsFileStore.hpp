#ifndef ESP32_LITTLEFS_FILE_STORE_HPP
#define ESP32_LITTLEFS_FILE_STORE_HPP

#include "Log/LogService.hpp"
#include "Storage/IFileStore.hpp"

namespace Esp32
{
    /// Keeps the library's files on the flash partition called "storage"
    class LittleFsFileStore : public HeatTreatFurnace::Storage::IFileStore
    {
    public:
        explicit LittleFsFileStore(HeatTreatFurnace::Log::LogService& aLogger);
        ~LittleFsFileStore() override;
        LittleFsFileStore(const LittleFsFileStore&) = delete;
        LittleFsFileStore& operator=(const LittleFsFileStore&) = delete;
        LittleFsFileStore(LittleFsFileStore&&) = delete;
        LittleFsFileStore& operator=(LittleFsFileStore&&) = delete;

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
        HeatTreatFurnace::Log::LogService& myLogger;
        bool myIsMounted = false;
    };
}

#endif // ESP32_LITTLEFS_FILE_STORE_HPP
