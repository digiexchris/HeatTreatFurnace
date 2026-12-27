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

        /// Average the reading while the SSR is on, ready for Calibrate
        void Track(float aReading, bool anIsSsrOn, Millis anElapsed);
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
        Millis myAverageTime{0};
        Millis myOnTime{0};
    };
}

#endif // HEATTREATFURNACE_CONTROL_CURRENT_METER_HPP
