#include "Storage/ProfileText.hpp"

#include "Text/Counting.hpp"
#include "Text/JsonReader.hpp"

#include <etl/to_string.h>

#include <chrono>
#include <cmath>
#include <optional>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        using Text::JsonReader;
        using Key = etl::string<32>;

        constexpr float FREEZING = 32.0F; ///< °F
        constexpr float DEGREES_F_PER_C = 1.8F;

        /// Returns true if the time is an object with whole, positive numbers. Parts left out are zero
        [[nodiscard]] bool ParseTime(JsonReader& aReader, std::chrono::seconds& aTime)
        {
            constexpr float MAX_PART = 100000.0F;
            constexpr std::chrono::hours MAX_TIME(1000);
            std::chrono::seconds total{0};
            Key key;
            bool isValid = aReader.BeginObject();

            while (aReader.NextKey(key))
            {
                float number = 0.0F;
                const bool isNumber = aReader.ReadNumber(number);
                isValid = isNumber && (number >= 0.0F) && (number <= MAX_PART) && (std::floor(number) >= number);
                if (isValid)
                {
                    const auto count = static_cast<std::int32_t>(number);
                    if (key == "hours")
                    {
                        total += std::chrono::hours(count);
                    }
                    else if (key == "minutes")
                    {
                        total += std::chrono::minutes(count);
                    }
                    else if (key == "seconds")
                    {
                        total += std::chrono::seconds(count);
                    }
                    else
                    {
                        // A misspelt part must not turn into no time at all
                        isValid = false;
                    }
                }
                if (!isValid)
                {
                    aReader.Fail();
                }
            }

            aTime = total;
            return isValid && (!aReader.HasError()) && (total.count() <= std::chrono::seconds(MAX_TIME).count());
        }

        constexpr const char* NOT_JSON = "This isn't valid JSON";

        /// Temperatures are kept to a thousandth, so that 2192 °F is exactly 1200 °C
        [[nodiscard]] float Round(float aValue)
        {
            constexpr float STEPS = 1000.0F;
            return std::round(aValue * STEPS) / STEPS;
        }

        [[nodiscard]] float ToCelsius(float aTemp, Furnace::TempUnit aUnit)
        {
            return (aUnit == Furnace::TempUnit::Fahrenheit) ? Round((aTemp - FREEZING) / DEGREES_F_PER_C) : aTemp;
        }

        [[nodiscard]] float FromCelsius(float aTemp, Furnace::TempUnit aUnit)
        {
            return (aUnit == Furnace::TempUnit::Fahrenheit) ? ((aTemp * DEGREES_F_PER_C) + FREEZING) : aTemp;
        }

        /// To a tenth of a degree, without a zero at the end
        void AppendNumber(etl::istring& aText, float aValue)
        {
            constexpr float TENTHS = 10.0F;
            const float rounded = std::round(aValue * TENTHS) / TENTHS;
            const bool isWhole = std::fabs(rounded - std::round(rounded)) < 0.01F;
            etl::format_spec format;
            (void)format.precision(isWhole ? 0U : 1U);
            (void)etl::to_string(rounded, aText, format, true);
        }

        void AppendUnit(etl::istring& aText, Furnace::TempUnit aUnit)
        {
            (void)aText.append((aUnit == Furnace::TempUnit::Fahrenheit) ? "°F" : "°C");
        }

        void SetStepError(ErrorText& anError, std::size_t aNumber, const char* aProblem)
        {
            anError = "Step ";
            (void)etl::to_string(aNumber, anError, true);
            (void)anError.append(aProblem);
        }

        void SetUnknown(ErrorText& anError, const Key& aKey)
        {
            anError = "Unknown setting \"";
            (void)anError.append(aKey);
            (void)anError.append("\"");
        }

        [[nodiscard]] bool ParseStep(JsonReader& aReader, Furnace::ProfileSegment& aSegment, std::size_t aNumber, ErrorText& anError)
        {
            Key key;
            bool hasTarget = false;
            bool hasRamp = false;
            bool hasDwell = false;
            const char* problem = "";
            bool isValid = aReader.BeginObject();
            if (!isValid)
            {
                problem = " must be an object";
            }

            while (aReader.NextKey(key))
            {
                if (key == "target")
                {
                    hasTarget = aReader.ReadNumber(aSegment.target);
                    problem = hasTarget ? "" : ": \"target\" must be a number";
                }
                else if (key == "ramp_time")
                {
                    hasRamp = ParseTime(aReader, aSegment.rampTime);
                    problem = hasRamp ? "" : ": \"ramp_time\" must have whole hours, minutes, and seconds, up to 1000 hours";
                }
                else if (key == "dwell_time")
                {
                    hasDwell = ParseTime(aReader, aSegment.dwellTime);
                    problem = hasDwell ? "" : ": \"dwell_time\" must have whole hours, minutes, and seconds, up to 1000 hours";
                }
                else
                {
                    SetStepError(anError, aNumber, ": unknown setting \"");
                    (void)anError.append(key);
                    (void)anError.append("\"");
                    isValid = false;
                }
                if ((*problem != '\0') || (!isValid))
                {
                    isValid = false;
                    aReader.Fail();
                }
            }

            if (isValid)
            {
                if (!hasTarget)
                {
                    problem = " needs a \"target\"";
                }
                else if (!hasRamp)
                {
                    problem = " needs a \"ramp_time\"";
                }
                else if (!hasDwell)
                {
                    problem = " needs a \"dwell_time\"";
                }
                else
                {
                    // Nothing is missing
                }
            }
            if (*problem != '\0')
            {
                SetStepError(anError, aNumber, problem);
                isValid = false;
            }

            return isValid;
        }

        [[nodiscard]] bool ParseSteps(JsonReader& aReader, Furnace::Profile& aProfile, ErrorText& anError)
        {
            bool isValid = aReader.BeginArray();
            aProfile.segments.clear();
            if (!isValid)
            {
                anError = "\"segments\" must be a list";
            }

            while (aReader.NextItem())
            {
                if (aProfile.segments.full())
                {
                    anError = "This profile has more than ";
                    (void)etl::to_string(Furnace::MAX_PROFILE_SEGMENTS, anError, true);
                    (void)anError.append(" steps");
                    isValid = false;
                }
                else
                {
                    Furnace::ProfileSegment segment;
                    isValid = ParseStep(aReader, segment, Text::Next(aProfile.segments.size()), anError);
                    aProfile.segments.push_back(segment);
                }
                if (!isValid)
                {
                    aReader.Fail();
                }
            }

            return isValid;
        }

        [[nodiscard]] bool ParseUnit(JsonReader& aReader, std::optional<Furnace::TempUnit>& aUnit)
        {
            etl::string<4> text;
            const bool isText = aReader.ReadString(text);
            const bool isCelsius = text == "C";
            const bool isFahrenheit = text == "F";
            if (isText && isCelsius)
            {
                aUnit = Furnace::TempUnit::Celsius;
            }
            else if (isText && isFahrenheit)
            {
                aUnit = Furnace::TempUnit::Fahrenheit;
            }
            else
            {
                aUnit.reset();
            }
            return aUnit.has_value();
        }

        /// Read one of the profile's own settings
        [[nodiscard]] bool ParseSetting(JsonReader& aReader, const Key& aKey, Furnace::Profile& aProfile, std::optional<Furnace::TempUnit>& aUnit, ErrorText& anError)
        {
            const char* problem = "";
            bool isValid = false;

            if (aKey == "description")
            {
                isValid = aReader.ReadString(aProfile.description);
                problem = "\"description\" must be text";
            }
            else if (aKey == "unit")
            {
                isValid = ParseUnit(aReader, aUnit);
                problem = "\"unit\" must be \"C\" or \"F\"";
            }
            else if (aKey == "start_temp")
            {
                isValid = aReader.ReadNumber(aProfile.startTemp);
                problem = "\"start_temp\" must be a number";
            }
            else if (aKey == "wait_within")
            {
                float wait = 0.0F;
                isValid = aReader.ReadNumber(wait);
                aProfile.waitWithin = wait;
                problem = "\"wait_within\" must be a number";
            }
            else if (aKey == "segments")
            {
                isValid = ParseSteps(aReader, aProfile, anError);
            }
            else
            {
                SetUnknown(anError, aKey);
            }

            if ((!isValid) && anError.empty())
            {
                anError = problem;
            }
            return isValid;
        }

        /// The unit can come after the temperatures, so they're converted at the end
        void Convert(Furnace::Profile& aProfile, Furnace::TempUnit aUnit, bool aHasStart)
        {
            aProfile.unit = aUnit;
            for (Furnace::ProfileSegment& segment : aProfile.segments)
            {
                segment.target = ToCelsius(segment.target, aUnit);
            }
            if (aHasStart)
            {
                aProfile.startTemp = ToCelsius(aProfile.startTemp, aUnit);
            }
            if (aProfile.waitWithin.has_value() && (aUnit == Furnace::TempUnit::Fahrenheit))
            {
                aProfile.waitWithin = Round(*aProfile.waitWithin / DEGREES_F_PER_C);
            }
        }

        [[nodiscard]] bool IsWaitValid(const Furnace::Profile& aProfile)
        {
            const float wait = aProfile.waitWithin.value_or(Furnace::MIN_WAIT_WITHIN);
            const bool isOff = (wait >= 0.0F) && (wait <= 0.0F);
            return isOff || (wait >= Furnace::MIN_WAIT_WITHIN);
        }

        /// Adds "1500°C. Your limits are 20 to 1200°C"
        void AppendLimits(ErrorText& anError, const Furnace::Profile& aProfile, float aTemp, float aMinTarget, float aMaxTarget)
        {
            AppendNumber(anError, FromCelsius(aTemp, aProfile.unit));
            AppendUnit(anError, aProfile.unit);
            (void)anError.append(". Your limits are ");
            AppendNumber(anError, FromCelsius(aMinTarget, aProfile.unit));
            (void)anError.append(" to ");
            AppendNumber(anError, FromCelsius(aMaxTarget, aProfile.unit));
            AppendUnit(anError, aProfile.unit);
        }

        void AppendTime(etl::istring& aText, const char* aName, std::chrono::seconds aTime)
        {
            (void)aText.append(",\"");
            (void)aText.append(aName);
            (void)aText.append("\":{\"hours\":");
            (void)etl::to_string(static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::hours>(aTime).count()), aText, true);
            (void)aText.append(",\"minutes\":");
            (void)etl::to_string(static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::minutes>(aTime % std::chrono::hours{1}).count()), aText, true);
            (void)aText.append(",\"seconds\":");
            (void)etl::to_string(static_cast<std::int64_t>((aTime % std::chrono::minutes{1}).count()), aText, true);
            (void)aText.append("}");
        }
    }

    bool ParseProfile(const etl::string_view& aText, Furnace::Profile& aProfile, ErrorText& anError)
    {
        std::optional<Furnace::TempUnit> unit;
        bool hasStart = false;
        aProfile.description.clear();
        aProfile.segments.clear();
        aProfile.startTemp = Furnace::DEFAULT_START_TEMP;
        aProfile.waitWithin.reset();
        anError.clear();

        // Checked first, so the message doesn't depend on where the mistake is
        JsonReader checker(aText);
        const bool isObject = checker.GetType() == JsonReader::Type::Object;
        const bool isSkipped = checker.Skip();
        const bool isFinished = checker.Finish();
        if (!(isObject && isSkipped && isFinished))
        {
            anError = NOT_JSON;
        }

        JsonReader reader(aText);
        Key key;
        const bool isBegun = reader.BeginObject();
        bool isReading = isBegun && anError.empty();
        while (isReading)
        {
            isReading = reader.NextKey(key);
            if (isReading)
            {
                if (key == "start_temp")
                {
                    hasStart = true;
                }
                isReading = ParseSetting(reader, key, aProfile, unit, anError);
            }
        }

        if (!anError.empty())
        {
            // The first mistake is the one to fix
        }
        else if (!unit.has_value())
        {
            anError = "This profile doesn't say which unit it's in. Add \"unit\": \"C\" or \"unit\": \"F\" to it";
        }
        else if (aProfile.segments.empty())
        {
            anError = "This profile has no steps. Add one in the editor";
        }
        else
        {
            Convert(aProfile, *unit, hasStart);
            if (!IsWaitValid(aProfile))
            {
                anError = "\"wait_within\" must be 0, or at least ";
                const bool isFahrenheit = aProfile.unit == Furnace::TempUnit::Fahrenheit;
                AppendNumber(anError, isFahrenheit ? (Furnace::MIN_WAIT_WITHIN * DEGREES_F_PER_C) : Furnace::MIN_WAIT_WITHIN);
                AppendUnit(anError, aProfile.unit);
            }
        }

        return anError.empty();
    }

    bool CheckLimits(const Furnace::Profile& aProfile, float aMinTarget, float aMaxTarget, ErrorText& anError)
    {
        std::size_t number = 0U;
        anError.clear();

        if (!((aProfile.startTemp >= aMinTarget) && (aProfile.startTemp <= aMaxTarget)))
        {
            anError = "The start temperature is ";
            AppendLimits(anError, aProfile, aProfile.startTemp, aMinTarget, aMaxTarget);
        }
        for (const Furnace::ProfileSegment& segment : aProfile.segments)
        {
            number = Text::Next(number);
            const bool isValid = (segment.target >= aMinTarget) && (segment.target <= aMaxTarget);
            if ((!isValid) && anError.empty())
            {
                SetStepError(anError, number, " has a target of ");
                AppendLimits(anError, aProfile, segment.target, aMinTarget, aMaxTarget);
            }
        }

        return anError.empty();
    }

    void WriteProfile(const Furnace::Profile& aProfile, etl::istring& aText)
    {
        etl::format_spec format;
        (void)format.precision(3U);
        (void)aText.append("{\"unit\":\"C\",\"start_temp\":");
        (void)etl::to_string(aProfile.startTemp, aText, format, true);
        if (aProfile.waitWithin.has_value())
        {
            (void)aText.append(",\"wait_within\":");
            (void)etl::to_string(*aProfile.waitWithin, aText, format, true);
        }
        (void)aText.append(",\"segments\":[");
        const char* separator = "";

        for (const Furnace::ProfileSegment& segment : aProfile.segments)
        {
            (void)aText.append(separator);
            (void)aText.append("{\"target\":");
            (void)etl::to_string(segment.target, aText, format, true);
            AppendTime(aText, "ramp_time", segment.rampTime);
            AppendTime(aText, "dwell_time", segment.dwellTime);
            (void)aText.append("}");
            separator = ",";
        }

        (void)aText.append("]}");
    }
}
