#ifndef HEATTREATFURNACE_STORAGE_HISTORY_STORE_HPP
#define HEATTREATFURNACE_STORAGE_HISTORY_STORE_HPP

#include "Control/Mailbox.hpp"
#include "Log/LogService.hpp"
#include "Storage/IFileStore.hpp"

#include <etl/circular_buffer.h>

namespace HeatTreatFurnace::Storage
{
    /// Kept small, as there are thousands of them. Temperatures and current are in tenths
    struct HistoryPoint
    {
        std::uint32_t time = 0U; ///< Seconds since 1970
        std::int16_t kilnTemp = 0;
        std::int16_t targetTemp = 0; ///< 0 if there was none
        std::int16_t caseTemp = 0;
        std::int16_t current = 0; ///< Average since the point before
        std::uint32_t place = 0U; ///< Seconds into the profile, if hasPlace is set
        std::uint8_t power = 0U; ///< Average since the point before, in percent
        bool hasPlace = false; ///< A run was in progress, stopped, paused, or completed
        bool isWaiting = false; ///< The profile was waiting for the furnace to catch up
        bool isLidOpen = false;
    };

    using HistoryBuffer = etl::icircular_buffer<HistoryPoint>;
    inline constexpr std::size_t HISTORY_PAGE = 200U;
    using HistoryPage = etl::vector<HistoryPoint, HISTORY_PAGE>;

    /**
     * @brief Temperatures over the last day or so, kept in memory and saved in batches
     *
     * Call from the network task, never the control task: it writes to flash.
     */
    class HistoryStore
    {
    public:
        /// The size of the buffer sets how much is kept
        HistoryStore(IFileStore& aStore, HistoryBuffer& aBuffer, Control::Millis anInterval, Log::LogService& aLogger);

        /// Bring back what was saved before a restart
        void Load();

        /// Call regularly. Nothing is recorded until the time is known, so pass 0 until then
        void Update(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs);

        /// Write everything that's waiting. Call before a planned restart
        void Flush();

        /// Get the points after a time, oldest first. Returns true if there are more than fit on the page
        [[nodiscard]] bool Read(std::int64_t aSinceMs, std::size_t aLimit, HistoryPage& aPage) const;

        [[nodiscard]] Control::Millis GetInterval() const;
        [[nodiscard]] Control::Millis GetMaxAge() const;
        /// Time of the latest point, or 0
        [[nodiscard]] std::int64_t GetLatestTimeMs() const;

    private:
        [[nodiscard]] std::uint32_t PrivGetLatest() const;
        /// The time of the first point in a file, or zero if there is none
        [[nodiscard]] std::uint32_t PrivGetStart(const char* aName);
        void PrivAdd(const HistoryPoint& aPoint);
        void PrivLoadFile(const etl::string_view& aName);

        IFileStore& myStore;
        HistoryBuffer& myBuffer;
        Log::LogService& myLogger;
        etl::string<2048> myText;
        Control::Totals myTotals; ///< At the latest point
        Control::Millis myInterval;
        Control::Millis myFlushTime{0};
        std::uint32_t myFile = 0U; ///< Which file is being added to
        std::size_t myFileCount = 0U; ///< Points in it
        std::size_t myWaitingCount = 0U; ///< Points in the text
    };
}

#endif // HEATTREATFURNACE_STORAGE_HISTORY_STORE_HPP
