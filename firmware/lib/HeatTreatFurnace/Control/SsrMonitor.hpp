#ifndef HEATTREATFURNACE_CONTROL_SSR_MONITOR_HPP
#define HEATTREATFURNACE_CONTROL_SSR_MONITOR_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    /**
     * @brief Checks while heating that current starts and stops with the SSR
     *
     * A single failed check is only counted. Several in a row are a fault, with on and off checks counted separately,
     * because an SSR stuck on passes every on check.
     */
    class SsrMonitor
    {
    public:
        explicit SsrMonitor(const ControlConfig& aConfig);

        /// Call only while nothing is heating
        void SetConfig(const ControlConfig& aConfig);

        /**
         * @brief Call every cycle while heating, with K1 and K2 closed
         * @param aStatus With its currents in amps
         * @return The fault to trip, or None
         */
        FaultCode Update(const SsrStatus& aStatus, const CurrentLimits& aLimits, Millis anElapsed);

        /// Call when not heating
        void Reset();

        /// Failed checks since startup
        [[nodiscard]] std::uint32_t GetFailureCount() const;

    private:
        /// One of these for on checks, one for off checks
        struct Kind
        {
            Millis time{0}; ///< Since the last one that counted
            std::uint32_t checks = 0U; ///< Seen so far
            std::uint32_t switches = 0U; ///< At the last one that counted
            std::uint32_t failures = 0U; ///< In a row
        };

        /// Returns true if there's a new measurement, and it's time to count one
        static bool PrivIsDue(Kind& aKind, std::uint32_t aChecks, std::uint32_t aSwitches, Millis anElapsed);
        /// Returns true if it's one failure too many
        bool PrivCount(Kind& aKind, bool anIsGood);

        ControlConfig myConfig;
        Kind myOn;
        Kind myOff;
        std::uint32_t myFailureCount = 0U;
        bool myIsStarted = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_SSR_MONITOR_HPP
