#include "Sensors/Debouncer.hpp"

namespace HeatTreatFurnace::Sensors
{
    Debouncer::Debouncer(bool anIsClosed)
        : myIsClosed(anIsClosed)
    {
    }

    bool Debouncer::Update(bool anIsClosed, Control::Millis anElapsed)
    {
        constexpr Control::Millis SETTLE_TIME{20};
        bool hasChanged = false;

        if (anIsClosed == myIsClosed)
        {
            myTime = Control::Millis{0};
        }
        else
        {
            myTime += anElapsed;
            if (myTime.count() >= SETTLE_TIME.count())
            {
                myTime = Control::Millis{0};
                myIsClosed = anIsClosed;
                hasChanged = true;
            }
        }

        return hasChanged;
    }

    bool Debouncer::IsClosed() const
    {
        return myIsClosed;
    }
}
