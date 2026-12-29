#include <doctest/doctest.h>

#include "Storage/ProfileText.hpp"
#include "Text/Fields.hpp"
#include "Text/JsonReader.hpp"

#include <limits>
#include <random>
#include <string>

namespace HeatTreatFurnace::Test
{
    using namespace Text;

    namespace
    {
        bool IsValid(const std::string& aJson)
        {
            JsonReader reader(etl::string_view(aJson.data(), aJson.size()));
            return reader.Skip() && reader.Finish();
        }

        template <std::size_t SIZE = 32>
        std::string ReadString(const std::string& aJson)
        {
            JsonReader reader(etl::string_view(aJson.data(), aJson.size()));
            etl::string<SIZE> text;
            return reader.ReadString(text) ? std::string(text.c_str()) : "ERROR";
        }
    }

    TEST_SUITE("Text")
    {
        TEST_CASE("Valid JSON is accepted")
        {
            for (const char* json : {"{}", "[]", " [ ] ", "0", "-1.5e+3", "true", "null", "\"a\"", "[1,2,3]", "{\"a\":{\"b\":[1,{\"c\":null}]},\"d\":false}",
                                     "[[[[[[[[1]]]]]]]]"})
            {
                CAPTURE(json);
                CHECK(IsValid(json));
            }
        }

        TEST_CASE("Invalid JSON is refused")
        {
            for (const char* json : {"", " ", "{", "}", "[1,]", "[,1]", "[1 2]", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "{a:1}", "{\"a\":1 \"b\":2}", "tru", "nul", "1.",
                                     "-", ".5", "1e", "+1", "\"a", "\"\\x\"", "\"\\u12\"", "\"\\ud800\"", "\"\\udc00\"", "\"\\u0000\"", "[1}", "{\"a\":1]", "1 1", "\"a\nb\"",
                                     "[[[[[[[[[1]]]]]]]]]"})
            {
                CAPTURE(json);
                CHECK_FALSE(IsValid(json));
            }
        }

        TEST_CASE("Strings are unescaped, and cut between characters")
        {
            CHECK(ReadString(R"("a\"b\\c\/d\n\t")") == "a\"b\\c/d\n\t");
            CHECK(ReadString(R"("\u00b0C \u20AC \ud83d\ude00")") == "°C € 😀");
            CHECK(ReadString<4>("\"abcdef\"") == "abcd");
            CHECK(ReadString<4>("\"abc°d\"") == "abc");
            CHECK(ReadString<5>("\"abc€d\"") == "abc");
            CHECK(ReadString<4>("\"abc\\u00b0d\"") == "abc");
        }

        TEST_CASE("Damaged JSON never reads outside the text or gets stuck")
        {
            const std::string json = R"({"description":"a\u00b0\ud83d\ude00","segments":[{"target":100.5,"ramp_time":{"hours":1,"minutes":2},"dwell_time":{"seconds":3}}],"x":[true,null,-1e3]})";
            CHECK(IsValid(json));
            std::mt19937 random(1);
            for (int i = 0; i < 20000; ++i)
            {
                std::string damaged = json;
                for (int j = 0; j < 3; ++j)
                {
                    damaged[random() % damaged.size()] = static_cast<char>(random() % 4 == 0 ? random() % 256 : "{}[],:\"\\0u"[random() % 10]);
                }
                damaged.resize(random() % (damaged.size() + 1));
                damaged.shrink_to_fit();
                (void)IsValid(damaged);
                Furnace::Profile profile;
                Storage::ErrorText error;
                const bool isValid = Storage::ParseProfile(etl::string_view(damaged.data(), damaged.size()), profile, error);
                REQUIRE(isValid == error.empty());
            }
        }

        TEST_CASE("Text written as a JSON string reads back the same")
        {
            etl::string<64> json;
            AppendJsonString(json, "a\"b\\c\n°");
            CHECK(ReadString(json.c_str()) == "a\"b\\c\n°");
        }

        TEST_CASE("Fields read back, and a seal shows any change")
        {
            etl::string<256> text;
            AddField(text, "name", "a = b # c");
            AddField(text, "count", std::int64_t{-12345678901});
            AddField(text, "ratio", 0.812345F);
            Seal(text);

            etl::string_view name;
            std::int64_t count = 0;
            float ratio = 0.0F;
            CHECK(ReadField(text, "name", name));
            CHECK(name == "a = b # c");
            CHECK(ReadField(text, "count", count));
            CHECK(count == -12345678901);
            CHECK(ReadField(text, "ratio", ratio));
            CHECK(ratio == doctest::Approx(0.812345F));
            CHECK_FALSE(ReadField(text, "nam", name));
            CHECK_FALSE(ReadField(text, "name", count));

            CHECK(IsSealed(text));
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                CHECK_FALSE(IsSealed(etl::string_view(text.data(), i > text.size() - 2 ? 0 : i)));
                etl::string<256> changed = text;
                changed[i] = changed[i] == 'X' ? 'Y' : 'X';
                const bool isLastBreak = i == text.size() - 1;
                CHECK((isLastBreak || !IsSealed(changed)));
            }
        }

        TEST_CASE("Times are written in UTC")
        {
            etl::string<64> text;
            AppendTime(text, 1798381805123);
            CHECK(text == "2026-12-27T14:30:05Z");
            text.clear();
            AppendTime(text, 1709164800000);
            CHECK(text == "2024-02-29T00:00:00Z");

            const std::pair<std::int64_t, const char*> dates[] = {
                {0, "1970-01-01T00:00:00Z"}, {-1, "1969-12-31T23:59:59Z"}, {951782400000, "2000-02-29T00:00:00Z"},
                {978307199000, "2000-12-31T23:59:59Z"}, {4107542399000, "2100-02-28T23:59:59Z"}, {4107542400000, "2100-03-01T00:00:00Z"},
                {std::numeric_limits<std::int64_t>::max(), "9999-12-31T07:12:55Z"}};
            for (const auto& date : dates)
            {
                text.clear();
                AppendTime(text, date.first);
                CHECK(text == date.second);
            }
        }
    }
}
