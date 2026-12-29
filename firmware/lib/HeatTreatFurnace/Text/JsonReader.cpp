#include "Text/JsonReader.hpp"

#include "Text/Counting.hpp"

#include <etl/bit.h>
#include <etl/to_arithmetic.h>

#include <cmath>

namespace HeatTreatFurnace::Text
{
    namespace
    {
        constexpr const char* DIGITS = "0123456789";
        constexpr const char* HEX_DIGITS = "0123456789abcdef";
        constexpr const char* UPPER_HEX_DIGITS = "0123456789ABCDEF";

        /// UTF-8 characters are a first byte, and up to 3 of these
        constexpr std::uint32_t CONTINUATION = 0x80U;
        constexpr std::uint32_t CONTINUATION_MASK = 0xC0U;

        [[nodiscard]] std::uint32_t ToCode(char aCharacter)
        {
            return static_cast<std::uint32_t>(etl::bit_cast<std::uint8_t>(aCharacter));
        }

        [[nodiscard]] char ToChar(std::uint32_t aCode)
        {
            return etl::bit_cast<char>(static_cast<std::uint8_t>(aCode));
        }

        [[nodiscard]] bool IsContinuation(char aCharacter)
        {
            return (ToCode(aCharacter) & CONTINUATION_MASK) == CONTINUATION;
        }

        [[nodiscard]] bool IsIn(const char* someCharacters, char aCharacter)
        {
            const etl::string_view characters(someCharacters);
            return characters.find(aCharacter) < characters.size();
        }

        /// Add a byte. Once the text is full, mark it as cut short and ignore the rest
        void AppendByte(etl::istring& aText, char aByte, bool& anIsCut)
        {
            if (!anIsCut)
            {
                if (!aText.full())
                {
                    aText.push_back(aByte);
                }
                else
                {
                    anIsCut = true;
                    if (IsContinuation(aByte))
                    {
                        // Remove the character that doesn't fit
                        while ((!aText.empty()) && IsContinuation(aText.back()))
                        {
                            aText.pop_back();
                        }
                        if (!aText.empty())
                        {
                            aText.pop_back();
                        }
                    }
                }
            }
        }

        /// Encode a character as UTF-8, if all of it fits
        void AppendCharacter(etl::istring& aText, std::uint32_t aCode)
        {
            constexpr std::uint32_t LOW_BITS = 0x3FU;
            etl::string<4> bytes;

            if (aCode < 0x80U)
            {
                bytes.push_back(ToChar(aCode));
            }
            else if (aCode < 0x800U)
            {
                bytes.push_back(ToChar(0xC0U | (aCode >> 6U)));
                bytes.push_back(ToChar(CONTINUATION | (aCode & LOW_BITS)));
            }
            else if (aCode < 0x10000U)
            {
                bytes.push_back(ToChar(0xE0U | (aCode >> 12U)));
                bytes.push_back(ToChar(CONTINUATION | ((aCode >> 6U) & LOW_BITS)));
                bytes.push_back(ToChar(CONTINUATION | (aCode & LOW_BITS)));
            }
            else
            {
                bytes.push_back(ToChar(0xF0U | (aCode >> 18U)));
                bytes.push_back(ToChar(CONTINUATION | ((aCode >> 12U) & LOW_BITS)));
                bytes.push_back(ToChar(CONTINUATION | ((aCode >> 6U) & LOW_BITS)));
                bytes.push_back(ToChar(CONTINUATION | (aCode & LOW_BITS)));
            }

            if (bytes.size() <= aText.available())
            {
                (void)aText.append(bytes);
            }
        }
    }

    JsonReader::JsonReader(const etl::string_view& aText)
        : myText(aText)
    {
    }

    JsonReader::Type JsonReader::GetType()
    {
        const char next = PrivPeek();
        const bool isDigit = IsIn(DIGITS, next);
        const bool isWord = IsIn("tfn", next);
        Type type = Type::None;

        if (next == '{')
        {
            type = Type::Object;
        }
        else if (next == '[')
        {
            type = Type::Array;
        }
        else if (next == '"')
        {
            type = Type::String;
        }
        else if ((next == '-') || isDigit)
        {
            type = Type::Number;
        }
        else if (isWord)
        {
            type = Type::Word;
        }
        else
        {
            // Not a value
        }

        return myHasError ? Type::None : type;
    }

    bool JsonReader::BeginObject()
    {
        return PrivBegin('{', true);
    }

    bool JsonReader::BeginArray()
    {
        return PrivBegin('[', false);
    }

    bool JsonReader::NextKey(etl::istring& aKey)
    {
        bool hasKey = PrivNext('}');

        if (hasKey)
        {
            hasKey = ReadString(aKey);
        }
        if (hasKey)
        {
            hasKey = PrivTake(':');
        }

        return hasKey;
    }

    bool JsonReader::NextItem()
    {
        return PrivNext(']');
    }

    bool JsonReader::ReadString(etl::istring& aText)
    {
        constexpr std::uint32_t FIRST_PRINTABLE = 0x20U;
        aText.clear();
        bool isCut = false;
        bool isOpen = PrivTake('"');

        while (isOpen && (!myHasError))
        {
            const char next = PrivGet(myPosition);
            PrivAdvance();

            if (next == '"')
            {
                isOpen = false;
            }
            else if (next == '\\')
            {
                etl::string<4> character;
                PrivReadEscape(character);
                isCut = isCut || (character.size() > aText.available());
                if (!isCut)
                {
                    (void)aText.append(character);
                }
            }
            else if (ToCode(next) < FIRST_PRINTABLE)
            {
                // Also the end of the text
                Fail();
            }
            else
            {
                AppendByte(aText, next, isCut);
            }
        }

        return !myHasError;
    }

    bool JsonReader::ReadNumberText(etl::string_view& aText)
    {
        if (GetType() == Type::Number)
        {
            const std::size_t start = myPosition;

            if (PrivGet(myPosition) == '-')
            {
                PrivAdvance();
            }
            PrivSkipDigits();
            if (PrivGet(myPosition) == '.')
            {
                PrivAdvance();
                PrivSkipDigits();
            }
            if (IsIn("eE", PrivGet(myPosition)))
            {
                PrivAdvance();
                if (IsIn("+-", PrivGet(myPosition)))
                {
                    PrivAdvance();
                }
                PrivSkipDigits();
            }
            aText = myText.substr(start, Subtract(myPosition, start));
        }
        else
        {
            Fail();
        }

        return !myHasError;
    }

    bool JsonReader::ReadNumber(float& aNumber)
    {
        etl::string_view text;

        if (ReadNumberText(text))
        {
            const etl::to_arithmetic_result<float> result = etl::to_arithmetic<float>(text);
            if (result.has_value() && std::isfinite(result.value()))
            {
                aNumber = result.value();
            }
            else
            {
                Fail();
            }
        }

        return !myHasError;
    }

    bool JsonReader::Skip()
    {
        const std::size_t depth = myLevels.size();
        etl::string<1> text;
        etl::string_view number;

        do
        {
            bool isValid = false;
            switch (GetType())
            {
            case Type::Object:
                isValid = BeginObject();
                break;
            case Type::Array:
                isValid = BeginArray();
                break;
            case Type::String:
                isValid = ReadString(text);
                break;
            case Type::Number:
                isValid = ReadNumberText(number);
                break;
            case Type::Word:
                isValid = PrivSkipWord();
                break;
            case Type::None:
            default:
                Fail();
                break;
            }

            // Close everything that has ended, up to the next value
            bool hasValue = false;
            while (isValid && (!hasValue) && (!myHasError) && (myLevels.size() > depth))
            {
                hasValue = PrivNextInLevel();
            }
        }
        while ((!myHasError) && (myLevels.size() > depth));

        return !myHasError;
    }

    bool JsonReader::Finish()
    {
        PrivSkipSpaces();
        return (!myHasError) && myLevels.empty() && (myPosition == myText.size());
    }

    bool JsonReader::HasError() const
    {
        return myHasError;
    }

    void JsonReader::Fail()
    {
        myHasError = true;
    }

    char JsonReader::PrivPeek()
    {
        PrivSkipSpaces();
        return PrivGet(myPosition);
    }

    void JsonReader::PrivSkipSpaces()
    {
        while (IsIn(" \t\r\n", PrivGet(myPosition)))
        {
            PrivAdvance();
        }
    }

    void JsonReader::PrivAdvance(std::size_t aCount)
    {
        myPosition = Add(myPosition, aCount);
    }

    char JsonReader::PrivGet(std::size_t aPosition) const
    {
        return (aPosition < myText.size()) ? myText.at(aPosition) : '\0';
    }

    bool JsonReader::PrivTake(char aCharacter)
    {
        const char next = PrivPeek();

        if ((!myHasError) && (next == aCharacter))
        {
            PrivAdvance();
        }
        else
        {
            Fail();
        }

        return !myHasError;
    }

    bool JsonReader::PrivBegin(char aCharacter, bool anIsObject)
    {
        if (myLevels.full())
        {
            Fail();
        }
        else if (PrivTake(aCharacter))
        {
            Level level;
            level.isObject = anIsObject;
            myLevels.push_back(level);
        }
        else
        {
            // Failed already
        }

        return !myHasError;
    }

    bool JsonReader::PrivNext(char aClose)
    {
        bool hasNext = false;

        if (myHasError || myLevels.empty())
        {
            Fail();
        }
        else if (PrivPeek() == aClose)
        {
            PrivAdvance();
            myLevels.pop_back();
        }
        else
        {
            hasNext = myLevels.back().isEmpty ? true : PrivTake(',');
            myLevels.back().isEmpty = false;
        }

        return hasNext;
    }

    bool JsonReader::PrivNextInLevel()
    {
        etl::string<1> key;
        return myLevels.back().isObject ? NextKey(key) : NextItem();
    }

    void JsonReader::PrivReadEscape(etl::istring& aText)
    {
        const etl::string_view codes("\"\\/bfnrt");
        const etl::string_view values("\"\\/\b\f\n\r\t");
        const char code = PrivGet(myPosition);
        PrivAdvance();

        if (code == 'u')
        {
            constexpr std::uint32_t HIGH_SURROGATE = 0xD800U;
            constexpr std::uint32_t LOW_SURROGATE = 0xDC00U;
            constexpr std::uint32_t SURROGATE_MASK = 0xFC00U;
            constexpr std::uint32_t SURROGATE_BITS = 0x3FFU;
            constexpr std::uint32_t FIRST_IN_PAIR = 0x10000U;
            constexpr std::size_t PAIR_PREFIX_SIZE = 2U;
            std::uint32_t character = PrivReadHex();

            if ((character & SURROGATE_MASK) == HIGH_SURROGATE)
            {
                // Characters past 0xFFFF are written as a pair
                const bool hasPair = myText.substr(etl::min(myPosition, myText.size())).starts_with("\\u");
                PrivAdvance(PAIR_PREFIX_SIZE);
                const std::uint32_t low = PrivReadHex();
                if ((!hasPair) || ((low & SURROGATE_MASK) != LOW_SURROGATE))
                {
                    Fail();
                }
                character = Add(((character & SURROGATE_BITS) << 10U) | (low & SURROGATE_BITS), FIRST_IN_PAIR);
            }
            else if (((character & SURROGATE_MASK) == LOW_SURROGATE) || (character == 0U))
            {
                Fail();
            }
            else
            {
                // An ordinary character
            }

            if (!myHasError)
            {
                AppendCharacter(aText, character);
            }
        }
        else
        {
            const std::size_t index = codes.find(code);
            if (index < values.size())
            {
                aText.push_back(values.at(index));
            }
            else
            {
                Fail();
            }
        }
    }

    std::uint32_t JsonReader::PrivReadHex()
    {
        constexpr std::uint32_t DIGIT_COUNT = 4U;
        const etl::string_view lower(HEX_DIGITS);
        const etl::string_view upper(UPPER_HEX_DIGITS);
        std::uint32_t value = 0U;

        for (std::uint32_t i = 0U; i < DIGIT_COUNT; ++i)
        {
            const char digit = PrivGet(myPosition);
            PrivAdvance();
            std::size_t index = lower.find(digit);
            if (index >= lower.size())
            {
                index = upper.find(digit);
            }
            if (index >= upper.size())
            {
                Fail();
                index = 0U;
            }
            value = (value << 4U) | static_cast<std::uint32_t>(index);
        }

        return value;
    }

    void JsonReader::PrivSkipDigits()
    {
        if (!IsIn(DIGITS, PrivGet(myPosition)))
        {
            Fail();
        }
        while (IsIn(DIGITS, PrivGet(myPosition)))
        {
            PrivAdvance();
        }
    }

    bool JsonReader::PrivSkipWord()
    {
        const etl::string_view rest = myText.substr(etl::min(myPosition, myText.size()));

        constexpr std::size_t SHORT_SIZE = 4U;
        constexpr std::size_t FALSE_SIZE = 5U;
        const bool isTrue = rest.starts_with("true");
        const bool isFalse = rest.starts_with("false");
        const bool isNull = rest.starts_with("null");

        if (isTrue || isNull)
        {
            PrivAdvance(SHORT_SIZE);
        }
        else if (isFalse)
        {
            PrivAdvance(FALSE_SIZE);
        }
        else
        {
            Fail();
        }

        return !myHasError;
    }

    void AppendJsonString(etl::istring& aJson, const etl::string_view& aText)
    {
        constexpr std::uint32_t FIRST_PRINTABLE = 0x20U;
        aJson.push_back('"');

        for (const char character : aText)
        {
            if ((character == '"') || (character == '\\'))
            {
                aJson.push_back('\\');
                aJson.push_back(character);
            }
            else if (character == '\n')
            {
                (void)aJson.append("\\n");
            }
            else if (ToCode(character) < FIRST_PRINTABLE)
            {
                aJson.push_back(' ');
            }
            else
            {
                aJson.push_back(character);
            }
        }

        aJson.push_back('"');
    }
}
