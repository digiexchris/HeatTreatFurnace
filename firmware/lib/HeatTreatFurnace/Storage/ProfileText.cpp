#include "Storage/ProfileText.hpp"

#include "Text/Counting.hpp"
#include "Text/JsonReader.hpp"

#include <etl/to_string.h>

#include <chrono>
#include <cmath>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        using Text::JsonReader;
        using Key = etl::string<32>;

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

        [[nodiscard]] bool ParseSegment(JsonReader& aReader, Furnace::ProfileSegment& aSegment, const char*& aProblem)
        {
            Key key;
            bool hasTarget = false;
            bool hasRamp = false;
            bool hasDwell = false;
            bool isValid = aReader.BeginObject();
            aProblem = "is not an object";

            while (aReader.NextKey(key))
            {
                if (key == "target")
                {
                    aProblem = "\"target\" must be a number";
                    hasTarget = aReader.ReadNumber(aSegment.target);
                    isValid = hasTarget;
                }
                else if (key == "ramp_time")
                {
                    aProblem = "\"ramp_time\" must have whole hours, minutes, and seconds, up to 1000 hours";
                    hasRamp = ParseTime(aReader, aSegment.rampTime);
                    isValid = hasRamp;
                }
                else if (key == "dwell_time")
                {
                    aProblem = "\"dwell_time\" must have whole hours, minutes, and seconds, up to 1000 hours";
                    hasDwell = ParseTime(aReader, aSegment.dwellTime);
                    isValid = hasDwell;
                }
                else
                {
                    aProblem = "is not valid JSON";
                    isValid = aReader.Skip();
                }
                if (!isValid)
                {
                    aReader.Fail();
                }
            }

            if (isValid)
            {
                aProblem = aReader.HasError() ? "is not valid JSON" : "needs \"target\", \"ramp_time\", and \"dwell_time\"";
                isValid = (!aReader.HasError()) && hasTarget && hasRamp && hasDwell;
            }

            return isValid;
        }

        [[nodiscard]] bool ParseSegments(JsonReader& aReader, Furnace::Profile& aProfile, ErrorText& anError)
        {
            bool isValid = aReader.BeginArray();
            aProfile.segments.clear();

            while (aReader.NextItem())
            {
                if (aProfile.segments.full())
                {
                    anError = "The profile has more than ";
                    (void)etl::to_string(Furnace::MAX_PROFILE_SEGMENTS, anError, true);
                    (void)anError.append(" segments");
                    isValid = false;
                }
                else
                {
                    Furnace::ProfileSegment segment;
                    const char* problem = "";
                    isValid = ParseSegment(aReader, segment, problem);
                    if (isValid)
                    {
                        aProfile.segments.push_back(segment);
                    }
                    else
                    {
                        anError = "Segment ";
                        (void)etl::to_string(Text::Next(aProfile.segments.size()), anError, true);
                        (void)anError.append(": ");
                        (void)anError.append(problem);
                    }
                }
                if (!isValid)
                {
                    aReader.Fail();
                }
            }

            return isValid && (!aReader.HasError());
        }

        void AppendTime(etl::istring& aText, const char* aName, std::chrono::seconds aTime)
        {
            const std::chrono::hh_mm_ss time(aTime);
            (void)aText.append(",\"");
            (void)aText.append(aName);
            (void)aText.append("\":{\"hours\":");
            (void)etl::to_string(static_cast<std::int64_t>(time.hours().count()), aText, true);
            (void)aText.append(",\"minutes\":");
            (void)etl::to_string(static_cast<std::int64_t>(time.minutes().count()), aText, true);
            (void)aText.append(",\"seconds\":");
            (void)etl::to_string(static_cast<std::int64_t>(time.seconds().count()), aText, true);
            (void)aText.append("}");
        }
    }

    bool ParseProfile(const etl::string_view& aText, Furnace::Profile& aProfile, ErrorText& anError)
    {
        JsonReader reader(aText);
        Key key;
        bool isValid = reader.BeginObject();
        aProfile.description.clear();
        aProfile.segments.clear();
        aProfile.startTemp = Furnace::DEFAULT_START_TEMP;
        anError.clear();

        while (reader.NextKey(key))
        {
            if (key == "description")
            {
                isValid = reader.ReadString(aProfile.description);
            }
            else if (key == "start_temp")
            {
                isValid = reader.ReadNumber(aProfile.startTemp);
                if (!isValid)
                {
                    anError = "\"start_temp\" must be a number";
                }
            }
            else if (key == "segments")
            {
                isValid = ParseSegments(reader, aProfile, anError);
            }
            else
            {
                isValid = reader.Skip();
            }
        }

        const bool isFinished = reader.Finish();
        isValid = isValid && isFinished;
        if (isValid && aProfile.segments.empty())
        {
            anError = "The profile has no segments";
            isValid = false;
        }
        if ((!isValid) && anError.empty())
        {
            anError = "The profile is not valid JSON";
        }

        return isValid;
    }

    void WriteProfile(const Furnace::Profile& aProfile, etl::istring& aText)
    {
        etl::format_spec format;
        (void)format.precision(3U);
        (void)aText.append("{\"start_temp\":");
        (void)etl::to_string(aProfile.startTemp, aText, format, true);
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
