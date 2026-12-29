#ifndef HEATTREATFURNACE_TEXT_COUNTING_HPP
#define HEATTREATFURNACE_TEXT_COUNTING_HPP

#include <etl/type_traits.h>

#include <cstdint>
#include <limits>

namespace HeatTreatFurnace::Text
{
    /// Adds unsigned numbers, stopping at the largest instead of wrapping to zero
    template <typename T>
    [[nodiscard]] constexpr T Add(T aNumber, etl::type_identity_t<T> anOther)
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
    [[nodiscard]] constexpr T Subtract(T aNumber, etl::type_identity_t<T> anOther)
    {
        constexpr T NONE = 0U;
        return (aNumber < anOther) ? NONE : (aNumber - anOther);
    }

    /// Multiplies unsigned numbers, stopping at the largest instead of wrapping
    [[nodiscard]] constexpr std::uint32_t Multiply(std::uint32_t aNumber, std::uint32_t anOther)
    {
        constexpr std::uint64_t MAX = std::numeric_limits<std::uint32_t>::max();
        const std::uint64_t product = static_cast<std::uint64_t>(aNumber) * static_cast<std::uint64_t>(anOther);
        return static_cast<std::uint32_t>((product < MAX) ? product : MAX);
    }
}

#endif // HEATTREATFURNACE_TEXT_COUNTING_HPP
