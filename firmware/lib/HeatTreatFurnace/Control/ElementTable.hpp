#ifndef HEATTREATFURNACE_CONTROL_ELEMENT_TABLE_HPP
#define HEATTREATFURNACE_CONTROL_ELEMENT_TABLE_HPP

#include "Control/ControlTypes.hpp"

#include <optional>

namespace HeatTreatFurnace::Control
{
    /**
     * @brief Learns the element current at each kiln temperature, because an element's resistance changes with it
     *
     * Each band has two currents. The first follows the elements as they age, for working out the energy. The second is
     * the reference: it stays as it was when learning began, so that ageing can be measured and the current limits don't
     * drift with it.
     */
    class ElementTable
    {
    public:
        /// Bring back what was saved. Call before the first cycle
        void Restore(const ElementBands& someBands);

        /**
         * @brief Add a good measurement taken while the SSR was on
         * @param aReading The sensor's, less its zero
         * @param aFactor Amps for each unit of the reading, or 0 if it isn't calibrated yet
         */
        void Track(float aKilnTemp, float aReading, float aFactor);

        /// Forget the elements and learn again, starting with what this run has measured so far
        void Restart(float aFactor);

        /// Forget the elements, and take what another table learned
        void Replace(const ElementBands& someBands);

        /// Call when a run or manual hold is over. Averages what it measured into the table
        void EndRun(float aFactor);
        /// True if anything was measured since the last EndRun
        [[nodiscard]] bool HasRun() const;

        /// No value until the kiln's band has been learned
        [[nodiscard]] std::optional<float> GetCurrent(float aKilnTemp) const;
        /// From the nearest band that has one, or no value
        [[nodiscard]] std::optional<float> GetReference(float aKilnTemp) const;
        [[nodiscard]] const ElementReport& GetReport() const&;
        void GetReport() const&& = delete;

    private:
        /// What this run has measured in one band
        struct Measured
        {
            float mean = 0.0F;
            std::uint32_t count = 0U;
            bool isNew = false; ///< First learned in this run
        };

        /// Call before setting the band's own reference
        [[nodiscard]] float PrivFindReference(std::uint32_t aBand, float aCurrent, float aFactor) const;
        /// ELEMENT_BAND_COUNT if none has a reference
        [[nodiscard]] std::uint32_t PrivFindNearest(std::uint32_t aBand) const;
        void PrivLearn(std::uint32_t aBand, float aFactor);
        void PrivFinishRun(float aFactor);
        void PrivUpdateAgeing();

        ElementReport myReport;
        etl::array<Measured, ELEMENT_BAND_COUNT> myRun;
        bool myHasRun = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_ELEMENT_TABLE_HPP
