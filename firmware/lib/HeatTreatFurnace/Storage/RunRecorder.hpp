#ifndef HEATTREATFURNACE_STORAGE_RUN_RECORDER_HPP
#define HEATTREATFURNACE_STORAGE_RUN_RECORDER_HPP

#include "Control/Mailbox.hpp"
#include "Storage/LogStore.hpp"

namespace HeatTreatFurnace::Storage
{
    struct SavedRun
    {
        Furnace::Profile profile; ///< Has no segments if there is nothing to restore
        Control::RunPlace place;
    };

    /**
     * @brief Writes a log of each run and manual hold, and saves the run so that it can be resumed after a restart
     *
     * Call from the network task, never the control task: it writes to flash.
     */
    class RunRecorder
    {
    public:
        struct Options
        {
            Control::Millis saveInterval{std::chrono::minutes(1)};
            Control::Millis rowInterval{std::chrono::seconds(10)}; ///< 0 turns the logs off
            float voltage = 240.0F;
        };

        RunRecorder(IFileStore& aStore, LogStore& someLogs, const Control::Mailbox& aMailbox, Log::LogService& aLogger);

        void SetOptions(const Options& someOptions);

        /// Get the run saved before a restart. Pass it to ControlLoop::RestoreRun before the first cycle
        void Load(SavedRun& aRun);

        /// Call regularly, at least every second
        void Update(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs);

        /// Write everything that's waiting. Call before a planned restart
        void Flush(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs);

        /// Energy used by the run or manual hold, in kWh
        [[nodiscard]] float GetEnergy(const Control::Snapshot& aSnapshot) const;

        /// Kiln temperature when the run was saved, if it was restored and hasn't been resumed yet
        [[nodiscard]] std::optional<float> GetRestoredTemp() const;

    private:
        using LogName = etl::string<MAX_FILE_NAME>;

        [[nodiscard]] bool PrivLoadProfile(Furnace::Profile& aProfile);
        void PrivLoadPlace(SavedRun& aRun);
        void PrivRemove(const char* aName);
        void PrivSaveProfile(const Control::Snapshot& aSnapshot);
        void PrivSavePlace(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs);
        void PrivUpdateLog(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs);
        void PrivStartLog(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs, const etl::string_view& aTitle);
        void PrivAddRow(const Control::Snapshot& aSnapshot, std::int64_t aTimeMs, const etl::string_view& anEvent);
        void PrivWriteRows();
        [[nodiscard]] float PrivToEnergy(double aCharge) const;
        [[nodiscard]] static bool PrivIsHeating(Control::State aState);

        IFileStore& myStore;
        LogStore& myLogs;
        const Control::Mailbox& myMailbox;
        Log::LogService& myLogger;
        Options myOptions;
        Furnace::Profile myProfile;
        etl::string<6144> myText; ///< A profile or place on its way to or from its file
        etl::string<2048> myRows; ///< Waiting to be written
        LogName myRunLog; ///< Log of the latest run, even while a manual hold interrupts it
        LogName myHoldLog; ///< Log of the latest manual hold, so that a pause doesn't split it
        LogName myLog; ///< Log being written, or empty
        Control::Totals myRowTotals; ///< At the last row
        Control::Millis myWriteTime{0}; ///< When rows were last written
        Control::Millis mySaveTime{0}; ///< When the place was last saved, or tried
        std::optional<float> myRestoredTemp;
        std::uint32_t myProfileChecksum = 0U;
        std::uint32_t myProfileNumber = 0U;
        std::uint32_t myRunNumber = 0U;
        std::uint32_t myHoldNumber = 0U;
        std::uint32_t myJumpNumber = 0U;
        std::uint32_t mySegment = 0U;
        Control::State myState = Control::State::Off;
        bool myIsPlaceDue = false;
        bool myHasWriteFailed = false;
    };
}

#endif // HEATTREATFURNACE_STORAGE_RUN_RECORDER_HPP
