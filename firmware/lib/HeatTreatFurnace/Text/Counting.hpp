#ifndef HEATTREATFURNACE_TEXT_COUNTING_HPP
#define HEATTREATFURNACE_TEXT_COUNTING_HPP

#include <limits>

namespace HeatTreatFurnace::Text
{
    /// Adds unsigned numbers, stopping at the largest instead of wrapping to zero
    template <typename T>
    [[nodiscard]] constexpr T Add(T aNumber, T anOther)
    {
        constexpr T MAX = std::numeric_limits<T>::max();
        return ((MAX - aNumber) < anOther) ? MAX : (aNumber + anOther);
    }

    template <typename T>
    [[nodiscard]] constexpr T Next(T aNumber)
    {
        constexpr T ONE = 1U;
        return Add(aNumber, ONE);
    }

    /// Subtracts unsigned numbers, stopping at zero instead of wrapping to the largest
    template <typename T>
    [[nodiscard]] constexpr T Subtract(T aNumber, T anOther)
    {
        constexpr T NONE = 0U;
        return (aNumber < anOther) ? NONE : (aNumber - anOther);
    }
}

#endif // HEATTREATFURNACE_TEXT_COUNTING_HPP
