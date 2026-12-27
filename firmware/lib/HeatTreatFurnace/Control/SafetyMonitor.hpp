#ifndef HEATTREATFURNACE_CONTROL_SAFETY_MONITOR_HPP
#define HEATTREATFURNACE_CONTROL_SAFETY_MONITOR_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    /// Decides whether heating is allowed, with no knowledge of modes or profiles. Holds the latched fault
    class SafetyMonitor
    {
    public:
        explicit SafetyMonitor(const ControlConfig& aConfig);

        void Update(const Readings& aReadings);

        /// Latch a fault. The first one is kept as the cause
        void Trip(FaultCode aCode);

        /// Returns false if the readings would trip again at once
        bool TryClear(const Readings& aReadings);

        [[nodiscard]] bool HasFault() const;
        [[nodiscard]] FaultCode GetFault() const;

    private:
        [[nodiscard]] FaultCode PrivFindFault(const Readings& aReadings) const;

        ControlConfig myConfig;
        FaultCode myFault = FaultCode::None;
    };
}

#endif // HEATTREATFURNACE_CONTROL_SAFETY_MONITOR_HPP
