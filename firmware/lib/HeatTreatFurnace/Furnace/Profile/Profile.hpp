#ifndef HEAT_TREAT_FURNACE_PROFILE_HPP
#define HEAT_TREAT_FURNACE_PROFILE_HPP

#include <chrono>
#include <optional>
#include <string>
#include <vector>
#include <etl/string.h>
#include <etl/vector.h>

namespace HeatTreatFurnace::Furnace
{
    inline constexpr size_t MAX_PROFILE_SEGMENTS = 32;
    inline constexpr size_t MAX_PROFILE_NAME_LEN = 64;
    inline constexpr size_t MAX_PROFILE_DESC_LEN = 1024;
    inline constexpr float DEFAULT_START_TEMP = 20.0F;
    /// The profile clock can't wait for the temperature to be closer than this
    inline constexpr float MIN_WAIT_WITHIN = 3.0F;
    /**
     * @brief A segment of the profile, describing how long to get to the target, and how long to hold it

    *
     * uses std::chrono
    auto one_hour = hours(1);
    auto three_minutes = minutes(3);
    auto combined = one_hour + three_minutes;  // 63 minutes
    using namespace std::chrono_literals;
    auto span = 1h + 3min + 30s;
     */

    struct ProfileSegment
    {
        float target = 0.0f;
        std::chrono::seconds rampTime = std::chrono::seconds(0);
        std::chrono::seconds dwellTime = std::chrono::seconds(0);
    };

    /// The unit a profile is written in. Everything in memory is in °C
    enum class TempUnit : std::uint8_t
    {
        Celsius,
        Fahrenheit
    };

    /**
     * @brief Temperature profile to follow
     */
    struct Profile
    {
        etl::string<MAX_PROFILE_NAME_LEN> name;
        etl::string<MAX_PROFILE_DESC_LEN> description;
        etl::vector<ProfileSegment, MAX_PROFILE_SEGMENTS> segments;
        float startTemp = DEFAULT_START_TEMP; ///< Where the first ramp starts
        /// How close the furnace must be before the clock runs, and 0 to never wait. No value follows the preference
        std::optional<float> waitWithin;
        TempUnit unit = TempUnit::Celsius; ///< For messages
    };
} //HeatTreatFurnace::Profile

#endif //HEAT_TREAT_FURNACE_PROFILE_HPP
