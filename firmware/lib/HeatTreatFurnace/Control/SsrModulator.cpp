#include "Control/SsrModulator.hpp"

namespace HeatTreatFurnace::Control
{
    SsrModulator::SsrModulator(Millis aWindow)
        : myWindow(aWindow)
    {
    }

    bool SsrModulator::Update(float aPower, Millis anElapsed)
    {
        constexpr float PERCENT = 100.0F;
        const float window = static_cast<float>(myWindow.count());
        const float cycle = static_cast<float>(anElapsed.count());

        myPhase += anElapsed;
        if ((!myIsRunning) || (myPhase.count() >= myWindow.count()))
        {
            const float wanted = myOwedTime + ((window * aPower) / PERCENT);
            myOnTime = (wanted >= cycle) ? wanted : 0.0F;
            myOwedTime = (wanted >= cycle) ? 0.0F : wanted;
            myPhase = Millis{0};
            myIsRunning = true;
        }

        if (aPower <= 0.0F)
        {
            myOnTime = 0.0F;
            myOwedTime = 0.0F;
        }

        return static_cast<float>(myPhase.count()) < myOnTime;
    }

    void SsrModulator::Reset()
    {
        myPhase = Millis{0};
        myOnTime = 0.0F;
        myOwedTime = 0.0F;
        myIsRunning = false;
    }
}
