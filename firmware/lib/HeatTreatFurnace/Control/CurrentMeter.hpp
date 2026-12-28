#ifndef HEATTREATFURNACE_CONTROL_CURRENT_METER_HPP
#define HEATTREATFURNACE_CONTROL_CURRENT_METER_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"

#include <optional>

namespace HeatTreatFurnace::Control
{
    /// Turns the current sensor's reading into amps, and calibrates it against a clamp meter
    class CurrentMeter
    {
    public:
        explicit CurrentMeter(const ControlConfig& aConfig);

        /// Call only while nothing is heating
        void SetConfig(const ControlConfig& aConfig);

        [[nodiscard]] float ToAmps(float aReading) const;
        /// The reading less its zero, before it's scaled to amps
        [[nodiscard]] float TakeZero(float aReading) const;
        /// Amps for each unit of TakeZero's result, or 0 if it isn't calibrated
        [[nodiscard]] float GetFactor() const;

        /// Take this reading as no current. Returns false if it's too far from zero to be one
        bool TrySetZero(float aReading);

        /// Add a measurement taken while the SSR was on to the average that Calibrate uses
        void Track(float aReading);
        void ResetAverage();

        /// Set the factor from the true current, in amps
        Result Calibrate(float aTrueCurrent);

        /// New elements were fitted, so their normal current isn't known. The sensor stays calibrated
        void ForgetNormalCurrent();

        /// Ignored unless it's valid
        void SetCalibration(const Calibration& aCalibration);
        [[nodiscard]] static bool IsValid(const Calibration& aCalibration, const ControlConfig& aConfig);
        [[nodiscard]] Calibration GetCalibration() const;
        /// @param aReference The normal element current at this temperature, or no value if it isn't known
        [[nodiscard]] CurrentLimits GetLimits(std::optional<float> aReference = std::nullopt) const;

    private:
        ControlConfig myConfig;
        Calibration myCalibration;
        float myAverage = 0.0F;
        std::uint32_t myAverageCount = 0U;
    };
}

#endif // HEATTREATFURNACE_CONTROL_CURRENT_METER_HPP
