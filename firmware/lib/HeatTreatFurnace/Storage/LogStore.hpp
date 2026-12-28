#ifndef HEATTREATFURNACE_STORAGE_LOG_STORE_HPP
#define HEATTREATFURNACE_STORAGE_LOG_STORE_HPP

#include "Log/LogService.hpp"
#include "Storage/FurnaceClock.hpp"
#include "Storage/IFileStore.hpp"

namespace HeatTreatFurnace::Storage
{
    using LogTime = etl::string<24>;

    /// The CSV logs of runs and manual holds. Deletes the oldest to stay within the limits
    class LogStore
    {
    public:
        LogStore(IFileStore& aStore, Log::LogService& aLogger);

        /// The most logs to keep, from 1 to MAX_FILES - 1
        void SetLimit(std::uint32_t aLimit);

        /// Newest first. Valid until the next call
        void UpdateList();
        [[nodiscard]] const FileList& GetList() const&;
        void GetList() const&& = delete;
        /// For the name of a new log, so that they sort in order without a date
        [[nodiscard]] std::uint32_t GetNextNumber();
        /// When a log began, such as 2026-12-27T14:30:05Z, or empty if unknown
        void GetStart(const etl::string_view& aName, const FurnaceClock& aClock, LogTime& aTime);
        [[nodiscard]] std::optional<std::uint32_t> GetSize(const etl::string_view& aName);
        /// Read as much as fits, from an offset
        [[nodiscard]] bool Read(const etl::string_view& aName, std::uint32_t anOffset, etl::istring& aText);

        /**
         * @brief Add rows to a log, creating it if needed
         * @param aName Log to add to
         * @param someRows Text to add
         * @param aKeptName Another log not to delete when making room, or empty
         */
        [[nodiscard]] bool Append(const etl::string_view& aName, const etl::string_view& someRows, const etl::string_view& aKeptName);

    private:
        [[nodiscard]] static bool PrivIsName(const etl::string_view& aName);
        void PrivMakeRoom(const etl::string_view& aName, const etl::string_view& aKeptName, bool anIsNew);
        /// Returns false if there is none that may be deleted
        bool PrivRemoveOldest(const etl::string_view& aName, const etl::string_view& aKeptName);

        IFileStore& myStore;
        Log::LogService& myLogger;
        FileList myFiles;
        std::uint32_t myLimit = 40U;
    };
}

#endif // HEATTREATFURNACE_STORAGE_LOG_STORE_HPP
