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
         * @param aCurrent Element current, in amps
         * @param anIsSsrOn What the SSR has been commanded to do since the last cycle
         * @return The fault to trip, or None
         */
        FaultCode Update(float aCurrent, bool anIsSsrOn, const CurrentLimits& aLimits, Millis anElapsed);

        /// Call when not heating
        void Reset();

        /// Failed checks since startup
        [[nodiscard]] std::uint32_t GetFailureCount() const;

    private:
        FaultCode PrivCheck(float aCurrent, const CurrentLimits& aLimits);

        ControlConfig myConfig;
        Millis myTime{0}; ///< Since the SSR last switched
        Millis myNextCheck{0};
        std::uint32_t myFailureCount = 0U;
        std::uint32_t myOnFailures = 0U;
        std::uint32_t myOffFailures = 0U;
        bool myIsOn = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_SSR_MONITOR_HPP
