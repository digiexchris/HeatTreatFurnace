#ifndef HEATTREATFURNACE_STORAGE_LAST_RUN_STORE_HPP
#define HEATTREATFURNACE_STORAGE_LAST_RUN_STORE_HPP

#include "Control/ControlTypes.hpp"
#include "Furnace/Profile/Profile.hpp"
#include "Log/LogService.hpp"
#include "Storage/FurnaceClock.hpp"
#include "Storage/IFileStore.hpp"

#include <optional>

namespace HeatTreatFurnace::Storage
{
    struct LastRun
    {
        double charge = 0.0; ///< Amp-seconds, so the energy is right even if the line voltage is entered later
        std::int64_t endTimeMs = 0; ///< Since 1970, or 0 if unknown. Set and Find work it out from the end
        std::uint32_t end = 0U; ///< Clock seconds
        Control::Millis time{0}; ///< Real time, from the first start until it completed or stopped
        bool isCurrentCalibrated = false; ///< Without it, the charge isn't worth showing
        bool isEdited = false; ///< The profile was saved again since
    };

    /// kWh from amp-seconds
    [[nodiscard]] float ToEnergy(double aCharge, float aVoltage);

    /// The last run of each profile, kept apart from the profiles and logs, so it isn't in downloads and survives deleting a log
    class LastRunStore
    {
    public:
        static constexpr std::size_t MAX_ENTRIES = 32U; ///< As many as there can be profiles

        LastRunStore(IFileStore& aStore, const FurnaceClock& aClock, Log::LogService& aLogger);

        void Load();

        /// Names are file names. Does nothing if the profile's file no longer exists
        void Set(const etl::string_view& aName, const LastRun& aRun);
        [[nodiscard]] std::optional<LastRun> Find(const etl::string_view& aName) const;
        /// Call when the clock learns the date, so that it's kept once the clock forgets this startup
        void UpdateDates();
        void MarkEdited(const etl::string_view& aName);
        void Remove(const etl::string_view& aName);

        /// For a backup. Valid until the next call
        [[nodiscard]] etl::string_view Write();
        [[nodiscard]] static bool IsValid(const etl::string_view& aText);
        /// Only for the profiles that exist. Other profiles keep theirs
        void Restore(const etl::string_view& aText);

    private:
        struct Entry
        {
            etl::string<Furnace::MAX_PROFILE_NAME_LEN> name;
            LastRun run;
        };

        [[nodiscard]] std::size_t PrivFindIndex(const etl::string_view& aName) const;
        /// Take the next entry off the front of the text. Returns false when there are none left
        [[nodiscard]] static bool PrivTake(etl::string_view& aText, Entry& anEntry);
        /// Returns false if the profile's file no longer exists
        [[nodiscard]] bool PrivPut(const etl::string_view& aName, const LastRun& aRun);
        void PrivWrite(bool anIsBackup);
        void PrivSave();
        void PrivSetDate(LastRun& aRun) const;

        IFileStore& myStore;
        const FurnaceClock& myClock;
        Log::LogService& myLogger;
        etl::vector<Entry, MAX_ENTRIES> myEntries;
        etl::string<6144> myText;
    };
}

#endif // HEATTREATFURNACE_STORAGE_LAST_RUN_STORE_HPP
