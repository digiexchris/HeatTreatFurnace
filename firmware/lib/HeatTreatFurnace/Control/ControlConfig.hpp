#ifndef HEATTREATFURNACE_CONTROL_CONTROL_CONFIG_HPP
#define HEATTREATFURNACE_CONTROL_CONTROL_CONFIG_HPP

#include "Control/ControlTypes.hpp"
#include "Pid/PidConfig.hpp"

namespace HeatTreatFurnace::Control
{
    /// The current sensor's reading covers this much of the past: 2 mains cycles at 50 Hz
    inline constexpr Millis CURRENT_MEASURING_TIME{40};

    /// Settings for the control cycle. The current limits are placeholders until measured on the bench
    struct ControlConfig
    {
        Millis ssrWindow{100};
        Millis ssrSwitchTime{20}; ///< From its datasheet
        Millis contactorSettleTime{250};
        Millis maxReadingAge{2000};
        float minTargetTemp = 20.0F;
        float maxTargetTemp = 1200.0F;
        float minKilnTemp = -10.0F;
        float maxKilnTemp = 1200.0F;
        float maxCaseTemp = 70.0F;
        float bandWidth = 25.0F; ///< Outside it, the PID hands over to full power or none
        float profileWait = 25.0F; ///< Outside it, the profile clock waits. 0 never waits. A profile can have its own
        float bandMargin = 2.0F; ///< Extra width for leaving either of them, so they don't flicker
        float lowTempThreshold = 250.0F;
        float lowTempMaxPower = 50.0F;
        float maxOffCurrent = 0.5F;
        float minOnCurrent = 5.0F;
        float maxOnCurrent = 60.0F;
        /// Once calibrated, the current while on must be within this share of the normal current
        float currentTolerance = 0.3F;
        float maxZeroOffset = 2.0F;
        float minCalibrationFactor = 0.5F;
        float maxCalibrationFactor = 2.0F;
        std::uint32_t minCalibrationReadings = 5U; ///< Measurements to average before calibrating
        Millis sensorFaultWindow{10000};
        std::uint32_t sensorFaultLimit = 5U; ///< Bad readings within the window before a fault, up to FaultCounter::MAX_LIMIT
        std::uint32_t ssrCheckFailLimit = 3U; ///< Failed checks in a row before a fault
        Millis noRiseTime{std::chrono::minutes(15)}; ///< At full power; longer at less. 0 turns the check off
        float minRise = 5.0F;
        bool isLidSwitchFitted = true;
        Millis lidOpenLimit{std::chrono::minutes(15)}; ///< Longest pause before heating no longer resumes by itself
        Millis lidCloseDelay{2000}; ///< A chattering switch must not start the heat
    };

    /// Everything about control that can be changed in the preferences
    struct ControlSettings
    {
        ControlConfig config;
        Pid::PidConfig pid;
    };
}

#endif // HEATTREATFURNACE_CONTROL_CONTROL_CONFIG_HPP
