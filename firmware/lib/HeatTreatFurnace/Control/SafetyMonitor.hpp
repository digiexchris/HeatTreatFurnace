#ifndef HEATTREATFURNACE_CONTROL_SAFETY_MONITOR_HPP
#define HEATTREATFURNACE_CONTROL_SAFETY_MONITOR_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"
#include "Control/FaultCounter.hpp"

namespace HeatTreatFurnace::Control
{
    /// Decides whether heating is allowed, with no knowledge of modes or profiles. Holds the latched fault
    class SafetyMonitor
    {
    public:
        explicit SafetyMonitor(const ControlConfig& aConfig);

        /// Call only while nothing is heating
        void SetConfig(const ControlConfig& aConfig);

        /// Check the readings against the outputs in effect since the last cycle
        void Update(const Readings& aReadings, const PowerRequest& anOutputs, const CurrentLimits& aLimits, Millis anElapsed);

        /// Latch a fault. The first one is kept as the cause, and the latest other one as a consequence
        void Trip(FaultCode aCode);

        /// Returns what is still wrong, or None if the fault is cleared
        [[nodiscard]] FaultCode TryClear(const Readings& aReadings);

        [[nodiscard]] bool HasFault() const;
        /// False with a fault, and at startup until K2 is seen to be open
        [[nodiscard]] bool IsPowerAllowed() const;
        [[nodiscard]] FaultCode GetFault() const;
        /// A different fault seen after the first, such as K2 not opening
        [[nodiscard]] FaultCode GetFollowingFault() const;

    private:
        [[nodiscard]] FaultCode PrivFindCause(const Readings& aReadings) const;
        [[nodiscard]] FaultCode PrivFindPowerLeftOn(const Readings& aReadings) const;
        [[nodiscard]] static FaultCode PrivFindStuckButton(const Readings& aReadings);
        [[nodiscard]] FaultCode PrivFindTemperatureFault(const Readings& aReadings) const;
        [[nodiscard]] FaultCode PrivFindPowerFault(const Readings& aReadings, const PowerRequest& anOutputs, const CurrentLimits& aLimits) const;

        ControlConfig myConfig;
        FaultCounter myKilnErrors;
        FaultCounter myCaseErrors;
        Millis myK1WrongTime{0}; ///< How long K1's feedback has disagreed with its command
        Millis myK1OpenTime{0}; ///< How long K1 has been commanded open
        Millis myK2ReleasedTime{0}; ///< How long K2 has been released, but still closed
        FaultCode myFault = FaultCode::None;
        FaultCode myFollowingFault = FaultCode::None;
        bool myHasK2Opened = false; ///< K2 was seen open since startup
    };
}

#endif // HEATTREATFURNACE_CONTROL_SAFETY_MONITOR_HPP
