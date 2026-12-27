#ifndef HEATTREATFURNACE_CONTROL_FAULT_COUNTER_HPP
#define HEATTREATFURNACE_CONTROL_FAULT_COUNTER_HPP

#include "Control/ControlTypes.hpp"

#include <etl/deque.h>

namespace HeatTreatFurnace::Control
{
    /// Tells occasional bad readings from a real problem: trips after a number of them within a time
    class FaultCounter
    {
    public:
        static constexpr std::size_t MAX_LIMIT = 16U;

        FaultCounter(std::uint32_t aLimit, Millis aWindow);

        /// Returns true if there were too many bad readings within the window
        bool Update(bool anIsBad, Millis anElapsed);
        void Reset();

    private:
        std::size_t myLimit;
        Millis myWindow;
        Millis myTime{0};
        etl::deque<Millis, MAX_LIMIT> myBadTimes;
    };
}

#endif // HEATTREATFURNACE_CONTROL_FAULT_COUNTER_HPP
