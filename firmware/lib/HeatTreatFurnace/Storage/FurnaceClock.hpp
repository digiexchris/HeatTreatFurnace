#ifndef HEATTREATFURNACE_STORAGE_FURNACE_CLOCK_HPP
#define HEATTREATFURNACE_STORAGE_FURNACE_CLOCK_HPP

#include "Control/ControlTypes.hpp"
#include "Log/LogService.hpp"
#include "Storage/IFileStore.hpp"

#include <etl/vector.h>

namespace HeatTreatFurnace::Storage
{
    /// The time from the start of one power-up to the next
    struct Startup
    {
        std::uint32_t start = 0U; ///< Clock seconds when it began
        std::int64_t zeroMs = 0; ///< The time of day when the clock was at 0, in milliseconds since 1970, or 0 if unknown
    };

    enum class TimeSource : std::uint8_t
    {
        None,
        Browser,
        Internet
    };

    /**
     * @brief Counts seconds that always go up, even across restarts, and knows the date once something tells it
     *
     * There's no battery, so a restart loses the time of day. History and logs are recorded in clock seconds, which
     * need no date. When the date arrives, it applies to everything since the startup. A startup that never learned the
     * date is still in the right order, but how long the furnace was off after it isn't known.
     */
    class FurnaceClock
    {
    public:
        static constexpr std::size_t MAX_STARTUPS = 32U;
        using Startups = etl::vector<Startup, MAX_STARTUPS>;
        /// Each startup begins at least this long after the last thing recorded before it, in seconds
        static constexpr std::uint32_t STARTUP_STEP = 600U;

        FurnaceClock(IFileStore& aStore, Log::LogService& aLogger);

        /// Call once, before anything else. Pass the latest clock seconds found in the saved history, or 0
        void Load(std::uint32_t aLatest);

        /// Call regularly with the time since startup
        void Update(Control::Millis anUptime);

        /// Set the time of day, in milliseconds since 1970. The internet's replaces a browser's, never the other way round
        void SetTime(std::int64_t aTimeMs, TimeSource aSource);

        [[nodiscard]] std::uint32_t GetSeconds() const;
        [[nodiscard]] std::int64_t GetMs() const;
        /// The time of day in milliseconds since 1970, or 0 if unknown
        [[nodiscard]] std::int64_t GetTimeMs() const;
        /// Turn clock seconds into the time of day, or 0 if unknown
        [[nodiscard]] std::int64_t ToTimeMs(std::uint32_t someSeconds) const;
        [[nodiscard]] TimeSource GetSource() const;
        /// Oldest first. The last is this one
        [[nodiscard]] const Startups& GetStartups() const&;
        void GetStartups() const&& = delete;
        /// Changes when the time of day is set or corrected
        [[nodiscard]] std::uint32_t GetChangeNumber() const;

    private:
        void PrivSave();

        IFileStore& myStore;
        Log::LogService& myLogger;
        Startups myStartups;
        Control::Millis myUptime{0};
        std::uint32_t myChangeNumber = 0U;
        TimeSource mySource = TimeSource::None;
    };
}

#endif // HEATTREATFURNACE_STORAGE_FURNACE_CLOCK_HPP
