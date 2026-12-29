#ifndef HEATTREATFURNACE_SETTINGS_PREFERENCES_HPP
#define HEATTREATFURNACE_SETTINGS_PREFERENCES_HPP

#include "Control/ControlConfig.hpp"
#include "Text/Equipment.hpp"

#include <etl/array.h>
#include <etl/string.h>
#include <etl/string_view.h>

#include <cstdint>

namespace HeatTreatFurnace::Settings
{
    enum class Kind : std::uint8_t
    {
        Whole,
        Real,
        OptionalReal, ///< Empty if it isn't known, which reads as 0
        RealOrOff, ///< A number, or 0 to turn it off
        Text,
        Secret ///< Text that is never sent to the browser
    };

    struct Definition
    {
        const char* name;
        const char* defaultValue;
        float min;
        float max; ///< For text, the longest length
        Kind kind;
        bool isControl; ///< Used by the control loop, so it can't change while heating
    };

    /**
     * @brief The preferences, with their limits and defaults
     *
     * The defaults here and in frontend/config.conf must match, which a test checks.
     */
    class Preferences
    {
    public:
        static constexpr std::size_t MAX_VALUE = 64U;
        static constexpr std::size_t COUNT = 60U;
        using ErrorText = etl::string<120>;

        /// Starts with the defaults
        Preferences();

        [[nodiscard]] static const etl::array<Definition, COUNT>& GetDefinitions();

        /// An unknown name gives an empty value, or 0
        [[nodiscard]] etl::string_view GetText(const etl::string_view& aName) const;
        [[nodiscard]] float GetNumber(const etl::string_view& aName) const;

        /// Returns false, and explains why, if there is no such preference or the value isn't allowed
        [[nodiscard]] bool Set(const etl::string_view& aName, const etl::string_view& aValue, ErrorText& anError);

        /// Check the preferences that depend on each other
        [[nodiscard]] bool Check(ErrorText& anError) const;

        /// Read "name = value" lines. Invalid ones are left at their current value. Returns how many there were
        std::uint32_t ReadText(const etl::string_view& aText);
        void WriteText(etl::istring& aText) const;

        /// Change the preferences given in a JSON object. An empty secret means it's unchanged. Use a copy: a failure can
        /// leave some of them changed
        [[nodiscard]] bool ReadJson(const etl::string_view& aJson, ErrorText& anError);
        /// Secrets are left empty
        void WriteJson(etl::istring& aJson) const;

        [[nodiscard]] Control::ControlSettings GetControlSettings() const;
        [[nodiscard]] Text::Equipment GetEquipment() const;
        [[nodiscard]] bool HasSameControlSettings(const Preferences& anOther) const;

    private:
        [[nodiscard]] Sensors::SensorConfig PrivGetSensor(bool anIsKiln) const;

        etl::array<etl::string<MAX_VALUE>, COUNT> myValues;
    };
}

#endif // HEATTREATFURNACE_SETTINGS_PREFERENCES_HPP
