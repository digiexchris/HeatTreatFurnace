#include "Text/Fields.hpp"

#include "Text/Counting.hpp"

#include <etl/crc32.h>
#include <etl/to_arithmetic.h>
#include <etl/to_string.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace HeatTreatFurnace::Text
{
    namespace
    {
        constexpr const char* CHECKSUM = "checksum";

        void AppendPadded(etl::istring& aText, std::int64_t aValue, std::uint32_t aWidth)
        {
            etl::format_spec format;
            (void)format.width(aWidth).fill('0');
            (void)etl::to_string(aValue, aText, format, true);
        }

        using Days = std::chrono::duration<std::int64_t, std::ratio<86400>>;
        using Months = std::chrono::duration<std::int64_t, std::ratio<2629746>>; // A twelfth of an average year
        using Years = std::chrono::duration<std::int64_t, std::ratio<31556952>>;

        struct Date
        {
            Years year;
            Months month;
            Days day;
        };

        /// Takes as many whole periods from the days as fit, up to a limit, and returns how many years they last
        [[nodiscard]] Years TakePeriods(Days& someDays, Days aLength, Years aPeriod, std::int64_t aLimit)
        {
            const std::int64_t count = std::min(someDays / aLength, aLimit);
            someDays -= aLength * count;
            return aPeriod * count;
        }

        /// From the time since 1970, in the Gregorian calendar. Limited to the years 0 to 9999.
        /// Counts in years that start in March, so that a leap day comes last
        [[nodiscard]] Date ToDate(Days aTime)
        {
            constexpr Days TO_1970{719468}; // From 1 March of year 0
            constexpr Days LAST{3652364}; // To 31 December 9999
            constexpr std::int64_t MOST = 24; // Periods of 400 years by then, and of 4 years in a century
            constexpr std::int64_t FOURTH = 3; // Counted from 0

            Days rest = std::clamp(aTime + TO_1970, Days::zero(), LAST);
            Years year = TakePeriods(rest, Days{146097}, Years{400}, MOST);
            year += TakePeriods(rest, Days{36524}, Years{100}, FOURTH); // The 4th century has a day more
            year += TakePeriods(rest, Days{1461}, Years{4}, MOST);
            year += TakePeriods(rest, Days{365}, Years{1}, FOURTH); // The 4th year has a day more

            const Months sinceMarch{((rest * 5) + Days{2}) / Days{153}}; // Each 5 months have 153 days
            const Days monthStart = ((Days{153} * sinceMarch.count()) + Days{2}) / 5;
            const bool isNextYear = sinceMarch >= Months{10};

            return {isNextYear ? (year + Years{1}) : year, isNextYear ? (sinceMarch - Months{9}) : (sinceMarch + Months{3}), (rest - monthStart) + Days{1}};
        }

        template <typename T>
        [[nodiscard]] bool ReadNumber(const etl::string_view& aText, const char* aName, T& aValue)
        {
            etl::string_view value;
            bool isValid = ReadField(aText, aName, value);
            if (isValid)
            {
                isValid = ToNumber(value, aValue);
            }
            return isValid;
        }

        [[nodiscard]] bool IsSpace(char aCharacter)
        {
            return (aCharacter == ' ') || (aCharacter == '\t') || (aCharacter == '\r');
        }
    }

    void AddField(etl::istring& aText, const char* aName, const etl::string_view& aValue)
    {
        (void)aText.append(aName);
        (void)aText.append(" = ");
        (void)aText.append(aValue.begin(), aValue.end());
        (void)aText.append("\n");
    }

    void AddField(etl::istring& aText, const char* aName, std::int64_t aValue)
    {
        etl::string<24> value;
        (void)etl::to_string(aValue, value);
        AddField(aText, aName, etl::string_view(value));
    }

    void AddField(etl::istring& aText, const char* aName, float aValue)
    {
        etl::string<32> value;
        etl::format_spec format;
        (void)format.precision(6U);
        (void)etl::to_string(aValue, value, format);
        AddField(aText, aName, etl::string_view(value));
    }

    void AddFlag(etl::istring& aText, const char* aName, bool aFlag)
    {
        AddField(aText, aName, etl::string_view(aFlag ? "1" : "0"));
    }

    bool TakeField(etl::string_view& aText, etl::string_view& aName, etl::string_view& aValue)
    {
        bool isFound = false;

        while ((!isFound) && (!aText.empty()))
        {
            const std::size_t end = etl::min(aText.find('\n'), aText.size());
            const etl::string_view line = Trim(aText.substr(0U, end));
            aText.remove_prefix(etl::min(Next(end), aText.size()));

            const std::size_t equals = line.find('=');
            if ((equals < line.size()) && (!line.starts_with('#')))
            {
                aName = Trim(line.substr(0U, equals));
                aValue = Trim(line.substr(Next(equals)));
                isFound = true;
            }
        }

        return isFound;
    }

    bool ReadField(const etl::string_view& aText, const char* aName, etl::string_view& aValue)
    {
        const etl::string_view wanted(aName);
        etl::string_view rest = aText;
        etl::string_view name;
        etl::string_view value;
        bool isFound = false;
        bool hasField = TakeField(rest, name, value);

        while (hasField && (!isFound))
        {
            isFound = name == wanted;
            if (!isFound)
            {
                hasField = TakeField(rest, name, value);
            }
        }

        if (isFound)
        {
            aValue = value;
        }

        return isFound;
    }

    bool ReadField(const etl::string_view& aText, const char* aName, std::int64_t& aValue)
    {
        return ReadNumber(aText, aName, aValue);
    }

    bool ReadField(const etl::string_view& aText, const char* aName, float& aValue)
    {
        return ReadNumber(aText, aName, aValue);
    }

    FieldReader::FieldReader(const etl::string_view& aText)
        : myText(aText)
    {
    }

    void FieldReader::Read(const char* aName, etl::string_view& aValue)
    {
        const bool isRead = ReadField(myText, aName, aValue);
        myIsValid = myIsValid && isRead;
    }

    void FieldReader::Read(const char* aName, std::int64_t& aValue)
    {
        const bool isRead = ReadField(myText, aName, aValue);
        myIsValid = myIsValid && isRead;
    }

    void FieldReader::Read(const char* aName, float& aValue)
    {
        const bool isRead = ReadField(myText, aName, aValue);
        myIsValid = myIsValid && isRead;
    }

    void FieldReader::ReadFlag(const char* aName, bool& aFlag)
    {
        std::int64_t value = 0;
        Read(aName, value);
        aFlag = value != 0;
    }

    bool FieldReader::ReadIfPresent(const char* aName, std::int64_t& aValue) const
    {
        return ReadField(myText, aName, aValue);
    }

    bool FieldReader::IsValid() const
    {
        return myIsValid;
    }

    bool ToNumber(const etl::string_view& aText, float& aValue)
    {
        const etl::to_arithmetic_result<float> result = etl::to_arithmetic<float>(aText);
        const bool isValid = result.has_value() && std::isfinite(result.value());

        if (isValid)
        {
            aValue = result.value();
        }

        return isValid;
    }

    bool ToNumber(const etl::string_view& aText, std::int64_t& aValue)
    {
        const etl::to_arithmetic_result<std::int64_t> result = etl::to_arithmetic<std::int64_t>(aText);

        if (result.has_value())
        {
            aValue = result.value();
        }

        return result.has_value();
    }

    etl::string_view Trim(const etl::string_view& aText)
    {
        std::size_t start = 0U;
        std::size_t end = 0U;
        std::size_t position = 0U;

        for (const char character : aText)
        {
            const std::size_t next = Next(position);
            if (!IsSpace(character))
            {
                start = (end == 0U) ? position : start;
                end = next;
            }
            position = next;
        }

        return aText.substr(start, Subtract(end, start));
    }

    std::uint32_t GetChecksum(const etl::string_view& aText)
    {
        etl::crc32 checksum;
        checksum.add(aText.begin(), aText.end());
        return checksum.value();
    }

    void Seal(etl::istring& aText)
    {
        const std::uint32_t checksum = GetChecksum(etl::string_view(aText));
        AddField(aText, CHECKSUM, static_cast<std::int64_t>(checksum));
    }

    bool IsSealed(const etl::string_view& aText)
    {
        std::int64_t expected = 0;
        bool isSealed = false;

        if (ReadField(aText, CHECKSUM, expected))
        {
            const std::size_t position = aText.rfind(CHECKSUM);
            const std::uint32_t checksum = GetChecksum(aText.substr(0U, position));
            isSealed = static_cast<std::int64_t>(checksum) == expected;
        }

        return isSealed;
    }

    void AppendTime(etl::istring& aText, std::int64_t aTimeMs)
    {
        const std::chrono::milliseconds time(aTimeMs);
        const Days day = std::chrono::floor<Days>(time);
        const std::chrono::seconds clock = std::chrono::floor<std::chrono::seconds>(time - day);
        const Date date = ToDate(day);

        AppendPadded(aText, date.year.count(), 4U);
        (void)aText.append("-");
        AppendPadded(aText, date.month.count(), 2U);
        (void)aText.append("-");
        AppendPadded(aText, date.day.count(), 2U);
        (void)aText.append("T");
        AppendPadded(aText, std::chrono::duration_cast<std::chrono::hours>(clock).count(), 2U);
        (void)aText.append(":");
        AppendPadded(aText, std::chrono::duration_cast<std::chrono::minutes>(clock % std::chrono::hours{1}).count(), 2U);
        (void)aText.append(":");
        AppendPadded(aText, (clock % std::chrono::minutes{1}).count(), 2U);
        (void)aText.append("Z");
    }
}
