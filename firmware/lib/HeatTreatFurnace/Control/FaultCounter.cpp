#include "Control/FaultCounter.hpp"

#include <algorithm>

namespace HeatTreatFurnace::Control
{
    FaultCounter::FaultCounter(std::uint32_t aLimit, Millis aWindow)
        : myLimit(std::clamp(static_cast<std::size_t>(aLimit), static_cast<std::size_t>(1U), MAX_LIMIT)),
          myWindow(aWindow)
    {
    }

    bool FaultCounter::Update(bool anIsBad, Millis anElapsed)
    {
        myTime += anElapsed;

        if (anIsBad)
        {
            if (myBadTimes.size() >= myLimit)
            {
                myBadTimes.pop_front();
            }
            myBadTimes.push_back(myTime);
        }

        bool isTripped = false;
        if (myBadTimes.size() >= myLimit)
        {
            const Millis span = myTime - myBadTimes.front();
            isTripped = span.count() <= myWindow.count();
        }

        return isTripped;
    }

    void FaultCounter::Reset()
    {
        myBadTimes.clear();
        myTime = Millis{0};
    }
}
