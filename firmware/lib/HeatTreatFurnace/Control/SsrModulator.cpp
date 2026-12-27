#include "Control/SsrModulator.hpp"

namespace HeatTreatFurnace::Control
{
    SsrModulator::SsrModulator(Millis aWindow)
        : myWindow(aWindow)
    {
    }

    bool SsrModulator::Update(float aPower, Millis anElapsed)
    {
        bool isOn = false;

        if (aPower <= 0.0F)
        {
            Reset();
        }
        else
        {
            myPhase += anElapsed;
            if ((!myIsRunning) || (myPhase.count() >= myWindow.count()))
            {
                myPhase = Millis{0};
                myWindowPower = aPower;
                myIsRunning = true;
            }

            const float onTime = (static_cast<float>(myWindow.count()) * myWindowPower) / 100.0F;
            isOn = static_cast<float>(myPhase.count()) < onTime;
        }

        return isOn;
    }

    void SsrModulator::Reset()
    {
        myPhase = Millis{0};
        myWindowPower = 0.0F;
        myIsRunning = false;
    }
}
