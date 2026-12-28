#ifndef HEATTREATFURNACE_STORAGE_ELEMENT_STORE_HPP
#define HEATTREATFURNACE_STORAGE_ELEMENT_STORE_HPP

#include "Control/ControlTypes.hpp"
#include "Log/LogService.hpp"
#include "Storage/IFileStore.hpp"

#include <etl/vector.h>

namespace HeatTreatFurnace::Storage
{
    /**
     * @brief Saves the learned element current, and decides when its drift is worth telling the user about
     *
     * Only when several runs in a row agree, so that noise or a day of low line voltage can't set it off.
     */
    class ElementStore
    {
    public:
        static constexpr std::size_t RUN_COUNT = 5U; ///< In a row, in the same direction

        ElementStore(IFileStore& aStore, Log::LogService& aLogger);

        /// For ControlLoop::RestoreElements. All zero if nothing usable was saved
        [[nodiscard]] Control::ElementBands Load();

        /// For a backup. Valid until the next call
        [[nodiscard]] etl::string_view Write();
        /// Returns false if the text is damaged
        [[nodiscard]] static bool Read(const etl::string_view& aText, Control::ElementBands& someBands);

        /// Call regularly. Writes only when something has changed
        void Update(const Control::ElementReport& aReport);

        /// How far the current has drifted, in percent, in steps of 10. 0 if there's nothing to tell, or it was dismissed
        [[nodiscard]] std::int32_t GetNotice() const;
        /// Until the next step
        void Dismiss();

    private:
        using Drifts = etl::vector<float, RUN_COUNT>;

        [[nodiscard]] static bool PrivRead(const etl::string_view& aText, Control::ElementBands& someBands, Drifts& someDrifts, std::int32_t& aDismissed);
        void PrivWrite();
        [[nodiscard]] std::int32_t PrivGetDrift() const;
        void PrivSave();

        IFileStore& myStore;
        Log::LogService& myLogger;
        Control::ElementReport mySaved;
        Drifts myDrifts; ///< Of the latest runs, oldest first
        std::int32_t myDismissed = 0; ///< In percent, as GetNotice gave it
        etl::string<2048> myText;
        bool myIsSaveDue = false;
        bool myHasSaveFailed = false;
    };
}

#endif // HEATTREATFURNACE_STORAGE_ELEMENT_STORE_HPP
