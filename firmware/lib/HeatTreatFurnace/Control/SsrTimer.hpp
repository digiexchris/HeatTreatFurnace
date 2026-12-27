#ifndef HEATTREATFURNACE_CONTROL_SSR_TIMER_HPP
#define HEATTREATFURNACE_CONTROL_SSR_TIMER_HPP

#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    /**
     * @brief Works out when the SSR switches and when its current should be measured
     *
     * The driver runs it from a hardware timer, so it doesn't depend on the control loop's timing: call Set with each new
     * command, then Update straight away and at each time Update asks for. It switches off by itself unless the
     * commands keep coming. See "SSR switching" in firmware/docs/control-architecture.md.
     *
     * Uses whole numbers only, because an ESP32 interrupt can't use the floating point unit. It has no locking: a driver
     * must keep the interrupt out while it calls Set or GetStatus.
     */
    class SsrTimer
    {
    public:
        struct Step
        {
            Micros next{0}; ///< Call Update again at this time, or sooner
            bool isOn = false; ///< Set the pin to this now
            bool isMeasurementDue = false; ///< Report the current over the 2 mains cycles that end now
            bool isMeasurementOn = false; ///< Whether the SSR was on for that measurement
        };

        void Set(const SsrCommand& aCommand, Micros aNow);
        Step Update(Micros aNow);

        /// Everything except the measurements, which the driver adds
        [[nodiscard]] SsrStatus GetStatus() const;

    private:
        /// Time at full power. One microsecond of one SsrCommand::power step, so that no division is needed to add it up
        using Heat = std::chrono::duration<std::int64_t, std::ratio_divide<std::micro, std::ratio<SsrCommand::FULL_POWER>>>;

        void PrivPlanWindow(Micros aNow);
        void PrivSwitch(bool anIsOn, Micros aNow);
        [[nodiscard]] Micros PrivGetCheckTime() const;

        SsrCommand myCommand;
        SsrStatus myStatus;
        Micros myAllowedUntil{0};
        Micros myLastUpdate{0};
        Micros myNextMeasurement{0};
        Micros myWindowStart{0};
        Micros myPulseEnd{0};
        Micros myWindowEnd{0};
        Micros myLastOnCheck{0};
        Micros myLastOffCheck{0};
        Heat myOwed{0}; ///< Not delivered yet. Negative if a check took some in advance
        bool myIsInWindow = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_SSR_TIMER_HPP
