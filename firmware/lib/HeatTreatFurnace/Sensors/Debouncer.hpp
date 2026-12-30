#ifndef HEATTREATFURNACE_SENSORS_DEBOUNCER_HPP
#define HEATTREATFURNACE_SENSORS_DEBOUNCER_HPP

#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Sensors
{
    /// Ignores a contact's bounce: a change only counts once it has lasted for 20 ms
    class Debouncer
    {
    public:
        explicit Debouncer(bool anIsClosed);

        /// Call about every millisecond. Returns true when the settled state changes
        bool Update(bool anIsClosed, Control::Millis anElapsed);
        [[nodiscard]] bool IsClosed() const;

    private:
        Control::Millis myTime{0}; ///< Since it last agreed with the settled state
        bool myIsClosed;
    };
}

#endif // HEATTREATFURNACE_SENSORS_DEBOUNCER_HPP
