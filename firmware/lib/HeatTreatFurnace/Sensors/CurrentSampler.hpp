#ifndef HEATTREATFURNACE_SENSORS_CURRENT_SAMPLER_HPP
#define HEATTREATFURNACE_SENSORS_CURRENT_SAMPLER_HPP

#include "Control/ControlTypes.hpp"

#include <etl/span.h>

#include <array>

namespace HeatTreatFurnace::Sensors
{
    /**
     * @brief How far the current sensor's signal swings, over 2 mains cycles
     *
     * A whole number until a task asks for the RMS, because an interrupt can't use the floating point unit.
     */
    struct Swing
    {
        static constexpr std::uint32_t SCALE = 256U;
        std::uint32_t meanSquare = 0U; ///< In the converter's steps, with the signal's middle removed, times SCALE
    };

    /// In the converter's steps
    [[nodiscard]] float GetRms(const Swing& aSwing);

    /// What the samples have shown so far
    struct CurrentReport
    {
        Swing latest;
        Swing peak; ///< The highest since the last Take
        Swing on; ///< The last measurement asked for while the SSR was on
        Swing off;
        Control::Micros mainsCycle{0}; ///< 0 until current has flowed for 3 cycles
        Control::Micros lastSample{0};
        std::uint32_t onChecks = 0U; ///< Measurements finished since startup
        std::uint32_t offChecks = 0U;
        std::uint32_t middle = 0U; ///< Where the signal rests, averaged over about a second
    };

    /**
     * @brief Measures the element current from a stream of samples
     *
     * The ESP32's driver runs it in an interrupt, so it uses whole numbers only, and does a little work for each sample. It has no
     * locking: a driver must keep the interrupt out while it calls anything else here.
     */
    class CurrentSampler
    {
    public:
        static constexpr std::int64_t SAMPLE_TIME = 50; ///< In microseconds: 20,000 a second
        static constexpr std::uint32_t MAX_SAMPLE = 4095U;

        /// Measure the 2 mains cycles that end at this time. Ask no later than that. Skipped if any of their samples were lost
        void Request(Control::Micros aTime, bool anIsOn);
        /// @param anEnd The time of the last one
        void AddSamples(const etl::span<const std::uint16_t>& someSamples, Control::Micros anEnd);
        [[nodiscard]] CurrentReport Take();

    private:
        static constexpr std::uint32_t CAPACITY = 1000U; ///< 2 cycles at 40 Hz

        void PrivChooseLength();
        void PrivAdd(std::uint32_t aSample);
        void PrivFindCycle(std::uint32_t aSample);
        /// The sample from this many samples ago. 1 is the latest
        [[nodiscard]] std::uint32_t PrivGetSample(std::uint32_t anAge) const;
        [[nodiscard]] std::uint64_t PrivGetSpread() const; ///< Their variance, times myCount squared
        [[nodiscard]] Swing PrivGetSwing(std::uint64_t aSpread) const;

        std::array<std::uint16_t, CAPACITY> mySamples{};
        CurrentReport myReport;
        Control::Micros myRequestTime{0};
        std::uint32_t mySum = 0U; ///< Of the latest myCount samples
        std::uint32_t mySquares = 0U; ///< Of their distances from the converter's middle
        std::uint32_t myCount = 0U;
        std::uint32_t myStored = 0U; ///< Without a gap
        std::uint32_t myNext = 0U; ///< Where the next one goes
        std::uint32_t myLength = 667U; ///< Samples in 2 mains cycles. 60 Hz until measured
        std::uint32_t myMiddle = 0U; ///< Times MIDDLE_SCALE
        std::uint32_t mySinceRise = 0U; ///< Samples since the signal last rose through its middle
        std::uint32_t myCrossing = 0U; ///< What mySinceRise was when it reached the middle this time, or 0 if it hasn't
        std::uint32_t myPeriod = 0U; ///< Average of the latest cycles, in samples times PERIOD_SCALE
        std::uint32_t myPeriods = 0U;
        bool myIsArmed = false; ///< It has been well below the middle, so rising through it counts
        bool myIsRequested = false;
        bool myIsRequestOn = false;
        bool myHasSamples = false;
    };
}

#endif // HEATTREATFURNACE_SENSORS_CURRENT_SAMPLER_HPP
