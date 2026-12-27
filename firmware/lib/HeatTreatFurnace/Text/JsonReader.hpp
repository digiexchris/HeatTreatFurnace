#ifndef HEATTREATFURNACE_TEXT_JSON_READER_HPP
#define HEATTREATFURNACE_TEXT_JSON_READER_HPP

#include <etl/string.h>
#include <etl/string_view.h>
#include <etl/vector.h>

#include <cstddef>
#include <cstdint>

namespace HeatTreatFurnace::Text
{
    /**
     * @brief Reads JSON one value at a time, without allocating memory
     *
     * Each key or item must be followed by reading or skipping its value. After any error, every call returns false.
     */
    class JsonReader
    {
    public:
        static constexpr std::size_t MAX_DEPTH = 8U;

        enum class Type : std::uint8_t
        {
            Object,
            Array,
            String,
            Number,
            Word, ///< true, false, or null
            None ///< Not a value
        };

        explicit JsonReader(const etl::string_view& aText);

        /// The type of the next value
        [[nodiscard]] Type GetType();

        bool BeginObject();
        /// Returns false at the end of the object. A key too long for the text is cut short
        bool NextKey(etl::istring& aKey);
        bool BeginArray();
        /// Returns false at the end of the array
        bool NextItem();

        /// A string too long for the text is cut short, between characters
        bool ReadString(etl::istring& aText);
        bool ReadNumber(float& aNumber);
        /// The number as it's written
        bool ReadNumberText(etl::string_view& aText);
        /// Read past a value of any type
        bool Skip();

        /// Stop reading, as if the JSON weren't valid
        void Fail();

        /// Returns true if everything was valid, and nothing follows
        [[nodiscard]] bool Finish();
        [[nodiscard]] bool HasError() const;

    private:
        struct Level
        {
            bool isObject = false;
            bool isEmpty = true;
        };

        void PrivSkipSpaces();
        /// The next character that isn't a space, without reading it
        [[nodiscard]] char PrivPeek();
        [[nodiscard]] char PrivGet(std::size_t aPosition) const;
        bool PrivTake(char aCharacter);
        bool PrivBegin(char aCharacter, bool anIsObject);
        /// Returns true if another key or item follows
        bool PrivNext(char aClose);
        bool PrivNextInLevel();
        void PrivReadEscape(etl::istring& aText);
        [[nodiscard]] std::uint32_t PrivReadHex();
        void PrivAdvance(std::size_t aCount = 1U);
        void PrivSkipDigits();
        bool PrivSkipWord();

        etl::string_view myText;
        std::size_t myPosition = 0U;
        etl::vector<Level, MAX_DEPTH> myLevels;
        bool myHasError = false;
    };

    /// Add a string in quotes, escaped
    void AppendJsonString(etl::istring& aJson, const etl::string_view& aText);
}

#endif // HEATTREATFURNACE_TEXT_JSON_READER_HPP
