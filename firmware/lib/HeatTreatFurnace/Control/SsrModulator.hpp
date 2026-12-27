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

        /**
         * @brief Returns true while the SSR should be on
         *
         * A new power applies from the next window, except zero, which turns it off at once for the rest of the window.
         * On time too short for a single cycle is saved up for a later window, so that small powers aren't rounded up.
         */
        bool Update(float aPower, Millis anElapsed);
        void Reset();

    private:
        Millis myWindow;
        Millis myPhase{0};
        float myOnTime = 0.0F; ///< Of this window, in milliseconds
        float myOwedTime = 0.0F; ///< Saved up, in milliseconds
        bool myIsRunning = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_SSR_MODULATOR_HPP
