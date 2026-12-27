#ifndef HEATTREATFURNACE_CONTROL_CURRENT_METER_HPP
#define HEATTREATFURNACE_CONTROL_CURRENT_METER_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"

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

        /// Take this reading as no current. Returns false if it's too far from zero to be one
        bool TrySetZero(float aReading);

        /// Add a measurement taken while the SSR was on to the average that Calibrate uses
        void Track(float aReading);
        void ResetAverage();

        /// Set the factor from the true current, in amps
        Result Calibrate(float aTrueCurrent);

        void SetCalibration(const Calibration& aCalibration);
        [[nodiscard]] Calibration GetCalibration() const;
        [[nodiscard]] CurrentLimits GetLimits() const;

    private:
        ControlConfig myConfig;
        Calibration myCalibration;
        float myAverage = 0.0F;
        std::uint32_t myAverageCount = 0U;
    };
}

#endif // HEATTREATFURNACE_CONTROL_CURRENT_METER_HPP
