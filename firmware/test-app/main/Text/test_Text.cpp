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

        TEST_CASE("Characters of every length are unescaped")
        {
            CHECK(ReadString(R"("\u0041\u007F")") == "A\x7F");
            CHECK(ReadString(R"("\u0080\u07FF")") == "\xC2\x80\xDF\xBF");
            CHECK(ReadString(R"("\u0800\uffff")") == "\xE0\xA0\x80\xEF\xBF\xBF");
            CHECK(ReadString(R"("\ud800\udc00\udbff\udfff")") == "\xF0\x90\x80\x80\xF4\x8F\xBF\xBF");
            CHECK(ReadString(R"("\uABcd")") == ReadString(R"("\uabCD")"));
            for (const char* json : {R"("\u00g0")", R"("\u004")", R"("\ud800\u0041")", R"("\ud800abcdef")", R"("\ud800\ndc00")", R"("\q")"})
            {
                CAPTURE(json);
                CHECK(ReadString(json) == "ERROR");
            }
            CHECK(ReadString<2>(R"("a\nb")") == "a\n"); // Exactly full before what's cut
            CHECK(ReadString<2>(R"("ab\n")") == "ab");
            CHECK(ReadString<4>("\"abcd\"") == "abcd");
        }

        TEST_CASE("Numbers that aren't, or don't fit")
        {
            const auto read = [](const char* aJson, float& aNumber)
            {
                JsonReader reader{etl::string_view(aJson)};
                return reader.ReadNumber(aNumber) && reader.Finish();
            };
            float number = 5.0F;
            for (const char* json : {"1e99", "-1e99", "\"1\"", "true", "[1]", "", "1x"})
            {
                CAPTURE(json);
                CHECK_FALSE(read(json, number));
            }
            CHECK(read("-12.5e1", number));
            CHECK(number == -125.0F);
        }

        TEST_CASE("Asking for the wrong thing fails, and stays failed")
        {
            etl::string<8> text;
            JsonReader outside{etl::string_view("1")};
            CHECK_FALSE(outside.NextItem()); // Not in an array
            CHECK(outside.HasError());
            CHECK(outside.GetType() == JsonReader::Type::None);
            CHECK_FALSE(outside.Skip());

            JsonReader keyless{etl::string_view("1")};
            CHECK_FALSE(keyless.NextKey(text));
            CHECK(keyless.HasError());

            const std::string deep(JsonReader::MAX_DEPTH + 1U, '[');
            JsonReader reader(etl::string_view(deep.data(), deep.size()));
            for (std::size_t i = 0U; i < JsonReader::MAX_DEPTH; ++i)
            {
                REQUIRE(reader.BeginArray());
                REQUIRE(reader.NextItem());
            }
            CHECK_FALSE(reader.BeginArray());
            CHECK(reader.HasError());

            JsonReader failed{etl::string_view("[1]")};
            REQUIRE(failed.BeginArray());
            failed.Fail();
            CHECK_FALSE(failed.NextItem());
            CHECK_FALSE(failed.Finish());

            JsonReader word{etl::string_view("nothing")};
            CHECK(word.GetType() == JsonReader::Type::Word);
            CHECK_FALSE(word.Skip());
        }

        TEST_CASE("Control characters can't get into JSON")
        {
            etl::string<64> json;
            AppendJsonString(json, "a\tb\x1F c\r");
            CHECK(json == "\"a b  c \"");
        }

        TEST_CASE("One missing field of any type makes a file invalid")
        {
            const etl::string_view text("name = a\nratio = 0.5\ncount = 3\nflag = 1\n");
            etl::string_view name;
            float ratio = 0.0F;
            std::int64_t count = 0;
            bool isSet = false;
            FieldReader all(text);
            all.Read("name", name);
            all.Read("ratio", ratio);
            all.Read("count", count);
            all.ReadFlag("flag", isSet);
            CHECK(all.IsValid());
            CHECK(name == "a");
            CHECK(ratio == 0.5F);
            CHECK(count == 3);
            CHECK(isSet);

            FieldReader noName(text);
            noName.Read("nam", name);
            noName.Read("count", count);
            CHECK_FALSE(noName.IsValid());
            FieldReader noRatio(text);
            noRatio.Read("rate", ratio);
            noRatio.Read("name", name);
            CHECK_FALSE(noRatio.IsValid());
            FieldReader noCount(text);
            noCount.Read("counts", count);
            noCount.Read("ratio", ratio);
            CHECK_FALSE(noCount.IsValid());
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
