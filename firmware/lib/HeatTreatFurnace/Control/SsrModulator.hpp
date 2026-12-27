#ifndef HEATTREATFURNACE_CONTROL_SSR_MODULATOR_HPP
#define HEATTREATFURNACE_CONTROL_SSR_MODULATOR_HPP

#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    /// Turns a power percentage into on time within a repeating window
    class SsrModulator
    {
    public:
        explicit SsrModulator(Millis aWindow);

        /// Returns true while the SSR should be on. A new power applies from the next window, except zero, which applies at once
        bool Update(float aPower, Millis anElapsed);
        void Reset();

    private:
        Millis myWindow;
        Millis myPhase{0};
        float myWindowPower = 0.0F;
        bool myIsRunning = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_SSR_MODULATOR_HPP
