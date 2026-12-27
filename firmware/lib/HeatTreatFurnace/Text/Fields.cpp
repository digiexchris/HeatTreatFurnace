#include "Text/Fields.hpp"

#include "Text/Counting.hpp"

#include <etl/crc32.h>
#include <etl/to_arithmetic.h>
#include <etl/to_string.h>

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

    void AppendTime(etl::istring& aText, std::int64_t aTimeMs, bool anIsForFileName)
    {
        const std::chrono::sys_time<std::chrono::milliseconds> time{std::chrono::milliseconds(aTimeMs)};
        const auto day = std::chrono::floor<std::chrono::days>(time);
        const std::chrono::year_month_day date(day);
        const std::chrono::hh_mm_ss clock(std::chrono::floor<std::chrono::seconds>(time - day));
        const char* const colon = anIsForFileName ? "-" : ":";

        AppendPadded(aText, static_cast<std::int64_t>(static_cast<std::int32_t>(date.year())), 4U);
        (void)aText.append("-");
        AppendPadded(aText, static_cast<std::int64_t>(static_cast<std::uint32_t>(date.month())), 2U);
        (void)aText.append("-");
        AppendPadded(aText, static_cast<std::int64_t>(static_cast<std::uint32_t>(date.day())), 2U);
        (void)aText.append(anIsForFileName ? "_" : "T");
        AppendPadded(aText, clock.hours().count(), 2U);
        (void)aText.append(colon);
        AppendPadded(aText, clock.minutes().count(), 2U);
        (void)aText.append(colon);
        AppendPadded(aText, clock.seconds().count(), 2U);
        (void)aText.append(anIsForFileName ? "" : "Z");
    }
}
