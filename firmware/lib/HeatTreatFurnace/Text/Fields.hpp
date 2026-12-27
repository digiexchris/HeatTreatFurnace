#ifndef HEATTREATFURNACE_TEXT_FIELDS_HPP
#define HEATTREATFURNACE_TEXT_FIELDS_HPP

#include <etl/string.h>
#include <etl/string_view.h>

#include <cstdint>
#include <limits>

namespace HeatTreatFurnace::Text
{
    /// Fields are kept as text, one "name = value" per line. Lines starting with # are ignored
    void AddField(etl::istring& aText, const char* aName, const etl::string_view& aValue);
    void AddField(etl::istring& aText, const char* aName, std::int64_t aValue);
    void AddFlag(etl::istring& aText, const char* aName, bool aFlag);
    /// Keeps 6 decimals
    void AddField(etl::istring& aText, const char* aName, float aValue);

    /// Take the next field off the front of the text. Returns false when there are none left
    [[nodiscard]] bool TakeField(etl::string_view& aText, etl::string_view& aName, etl::string_view& aValue);

    /// Each returns false if the field is missing or isn't valid, and leaves the value alone
    [[nodiscard]] bool ReadField(const etl::string_view& aText, const char* aName, etl::string_view& aValue);
    [[nodiscard]] bool ReadField(const etl::string_view& aText, const char* aName, std::int64_t& aValue);
    [[nodiscard]] bool ReadField(const etl::string_view& aText, const char* aName, float& aValue);

    /// Reads several fields, and remembers whether any was missing or not valid
    class FieldReader
    {
    public:
        explicit FieldReader(const etl::string_view& aText);

        void Read(const char* aName, etl::string_view& aValue);
        void Read(const char* aName, std::int64_t& aValue);
        void Read(const char* aName, float& aValue);
        void ReadFlag(const char* aName, bool& aFlag);

        /// A whole number that must fit the type
        template <typename T>
        void ReadWhole(const char* aName, T& aValue)
        {
            std::int64_t value = -1;
            Read(aName, value);
            if ((value >= 0) && (value <= static_cast<std::int64_t>(std::numeric_limits<T>::max())))
            {
                aValue = static_cast<T>(value);
            }
            else
            {
                myIsValid = false;
            }
        }

        /// For a field that files from an older version don't have. Returns false if it's missing
        [[nodiscard]] bool ReadIfPresent(const char* aName, std::int64_t& aValue) const;

        [[nodiscard]] bool IsValid() const;

    private:
        etl::string_view myText;
        bool myIsValid = true;
    };

    [[nodiscard]] bool ToNumber(const etl::string_view& aText, float& aValue);
    [[nodiscard]] bool ToNumber(const etl::string_view& aText, std::int64_t& aValue);
    [[nodiscard]] etl::string_view Trim(const etl::string_view& aText);

    [[nodiscard]] std::uint32_t GetChecksum(const etl::string_view& aText);
    /// Add a checksum of everything so far as the last field
    void Seal(etl::istring& aText);
    /// Returns false if the text was changed or cut short since it was sealed
    [[nodiscard]] bool IsSealed(const etl::string_view& aText);

    /// Add a UTC time, such as 2026-12-27T14:30:05Z, or 2026-12-27_14-30-05 in a file name
    void AppendTime(etl::istring& aText, std::int64_t aTimeMs, bool anIsForFileName);
}

#endif // HEATTREATFURNACE_TEXT_FIELDS_HPP
