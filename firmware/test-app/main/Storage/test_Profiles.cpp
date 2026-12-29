#include <doctest/doctest.h>

#include "MemoryFileStore.hpp"
#include "mocks/LogBackend.hpp"

#include <doctest/trompeloeil.hpp>
#include "Storage/ProfileStore.hpp"

#include <fstream>
#include <memory>
#include <sstream>

namespace HeatTreatFurnace::Test
{
    using namespace Storage;

    namespace
    {
        const std::string SEGMENT = R"({"target":500,"ramp_time":{"hours":1,"minutes":30},"dwell_time":{"minutes":5,"seconds":10}})";

        std::string ProfileText(const std::string& someSegments)
        {
            return R"({"description":"A test","unit":"C","segments":[)" + someSegments + "]}";
        }

        struct ProfileFixture
        {
            MemoryFileStore files;
            MockLogBackend backend{Log::LogLevel::None};
            std::unique_ptr<trompeloeil::expectation> allowLog = NAMED_ALLOW_CALL(backend, WriteLog(trompeloeil::_, trompeloeil::_, trompeloeil::_));
            Log::LogService logger{&backend};
            FurnaceClock clock{files, logger};
            LastRunStore lastRuns{files, clock, logger};
            std::unique_ptr<ProfileStore> store = std::make_unique<ProfileStore>(files, lastRuns);
            ErrorText error;

            bool Save(const char* aName, const std::string& aText = ProfileText(SEGMENT))
            {
                return store->Save(aName, etl::string_view(aText.data(), aText.size()), error);
            }
        };
    }

    TEST_SUITE("Profiles")
    {
        TEST_CASE("A profile is read from JSON")
        {
            Furnace::Profile profile;
            ErrorText error;
            const std::string text = ProfileText(SEGMENT + "," + SEGMENT);
            REQUIRE(ParseProfile(text.c_str(), profile, error));
            CHECK(profile.description == "A test");
            CHECK(profile.startTemp == doctest::Approx(20.0F));
            REQUIRE(profile.segments.size() == 2);
            CHECK(profile.segments[1].target == doctest::Approx(500.0F));
            CHECK(profile.segments[1].rampTime == std::chrono::minutes(90));
            CHECK(profile.segments[1].dwellTime == std::chrono::seconds(310));
        }

        TEST_CASE("Good and bad files give the same answers as on the web page")
        {
            std::ifstream expected(std::string(PROFILE_TEST_DIR) + "/expected.txt");
            std::string line;
            int count = 0;
            while (std::getline(expected, line))
            {
                const std::string name = line.substr(0, line.find('\t'));
                CAPTURE(name);
                std::ifstream file(std::string(PROFILE_TEST_DIR) + "/" + name);
                const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

                ProfileFixture fixture;
                Furnace::Profile profile;
                const bool isValid = fixture.Save("a", text) && fixture.store->Load("a", profile, fixture.error) &&
                                     CheckLimits(profile, 20.0F, 1200.0F, fixture.error);
                std::string answer = fixture.error.c_str();
                if (isValid)
                {
                    std::ostringstream values;
                    values << "ok " << profile.startTemp << ' ';
                    profile.waitWithin.has_value() ? values << *profile.waitWithin : values << '-';
                    for (const auto& segment : profile.segments)
                    {
                        values << ' ' << segment.target;
                    }
                    answer = values.str();
                }
                CHECK(answer == line.substr(line.find('\t') + 1));
                ++count;
            }
            CHECK(count > 40);
        }

        TEST_CASE("The largest profile survives being written and read back")
        {
            Furnace::Profile profile;
            for (std::size_t i = 0; i < Furnace::MAX_PROFILE_SEGMENTS; ++i)
            {
                profile.segments.push_back({1199.875F, std::chrono::hours(1000), std::chrono::hours(999) + std::chrono::minutes(59) + std::chrono::seconds(59)});
            }
            profile.waitWithin = 12.5F;
            etl::string<6000> text;
            WriteProfile(profile, text);
            REQUIRE_FALSE(text.is_truncated());

            Furnace::Profile copy;
            ErrorText error;
            REQUIRE(ParseProfile(text, copy, error));
            REQUIRE(copy.segments.size() == profile.segments.size());
            CHECK(copy.waitWithin == 12.5F);
            CHECK(copy.segments[31].target == doctest::Approx(1199.875F));
            CHECK(copy.segments[31].rampTime == profile.segments[31].rampTime);
            CHECK(copy.segments[31].dwellTime == profile.segments[31].dwellTime);
        }

        TEST_CASE("Profiles are saved, listed, loaded, and deleted")
        {
            ProfileFixture fixture;
            CHECK(fixture.Save("b.json"));
            CHECK(fixture.Save("a"));
            fixture.files.files[{Folder::Profiles, "notes.txt"}] = "x";

            ProfileList list;
            fixture.store->List(list);
            REQUIRE(list.size() == 2);
            CHECK(list[0].name == "a.json");
            CHECK(list[0].description == "A test");
            CHECK(list[1].name == "b.json");

            Furnace::Profile profile;
            CHECK(fixture.store->Load("a", profile, fixture.error));
            CHECK(profile.name == "a.json");
            CHECK(fixture.store->Remove("a.json", fixture.error));
            CHECK_FALSE(fixture.store->Remove("a.json", fixture.error));
            CHECK_FALSE(fixture.store->Load("a", profile, fixture.error));
        }

        TEST_CASE("Names can't reach other files")
        {
            ProfileFixture fixture;
            for (const char* name : {"", ".json", "../x", "/etc/passwd", "a/b", "a\\b", ".hidden", "a\nb", "é",
                                     "a234567890123456789012345678901234567890123456789012345678901.json"})
            {
                CAPTURE(name);
                CHECK_FALSE(fixture.Save(name));
                CHECK_FALSE(fixture.store->Remove(name, fixture.error));
            }
            CHECK(fixture.files.files.empty());
        }

        TEST_CASE("An invalid profile doesn't replace a good one, and there's a limit to how many")
        {
            ProfileFixture fixture;
            CHECK(fixture.Save("a"));
            CHECK_FALSE(fixture.Save("a", "{}"));
            CHECK(fixture.files.At(Folder::Profiles, "a.json") == ProfileText(SEGMENT));
            CHECK_FALSE(fixture.Save("a", ProfileText(SEGMENT) + std::string(MAX_PROFILE_SIZE, ' ')));

            for (std::size_t i = 1; i < MAX_PROFILES; ++i)
            {
                CHECK(fixture.Save(("p" + std::to_string(i)).c_str()));
            }
            CHECK_FALSE(fixture.Save("one more"));
            CHECK(fixture.error == "There is only room for 32 profiles. Delete one first");
            CHECK(fixture.Save("a"));

            fixture.files.isWorking = false;
            CHECK_FALSE(fixture.Save("a"));
            CHECK_FALSE(fixture.error.empty());
        }

        TEST_CASE("The list shows each profile's length, highest temperature, description, and size")
        {
            ProfileFixture fixture;
            const std::string text = ProfileText(R"({"target":900,"ramp_time":{"hours":1},"dwell_time":{"minutes":5}},)" + SEGMENT);
            REQUIRE(fixture.Save("hot", text));
            REQUIRE(fixture.Save("cooling", R"({"start_temp":700,"segments":[)" + SEGMENT + R"(],"description":"Last","unit":"C","wait_within":0})"));
            fixture.files.files[{Folder::Profiles, "damaged.json"}] = R"({"description":"Still shown","unit":"C"})";
            fixture.files.files[{Folder::Profiles, "number.json"}] = R"({"description":5,"unit":"C"})";

            ProfileList list;
            fixture.store->List(list);
            REQUIRE(list.size() == 4);
            CHECK(list[0].description == "Last");
            CHECK(list[0].highestTemp == 700.0F);
            CHECK(list[0].length == std::chrono::seconds(5710));
            CHECK(list[1].description == "Still shown");
            CHECK(list[1].length == std::chrono::seconds(0));
            CHECK(list[2].description == "A test");
            CHECK(list[2].highestTemp == 900.0F);
            CHECK(list[2].length == std::chrono::seconds(3900 + 5710));
            CHECK(list[2].size == text.size());
            CHECK(list[3].description.empty());

            ProfileNames names;
            fixture.files.files[{Folder::Profiles, "notes.txt"}] = "x";
            fixture.store->ListNames(names);
            fixture.store->ListNames(names); // Twice must not list them twice
            REQUIRE(names.size() == 4);
            CHECK(names[2] == "hot.json");
        }

        TEST_CASE("Each refusal says why, and success clears the last one")
        {
            ProfileFixture fixture;
            CHECK_FALSE(fixture.Save("../x"));
            const std::string badName = fixture.error.c_str();
            CHECK_FALSE(badName.empty());
            CHECK(fixture.Save("a"));
            CHECK(fixture.error.empty());

            Furnace::Profile profile;
            CHECK_FALSE(fixture.store->Load("../x", profile, fixture.error));
            CHECK(fixture.error == "Profile not found, or too large");
            CHECK(fixture.store->Load("a", profile, fixture.error));
            CHECK(fixture.error.empty());

            CHECK_FALSE(fixture.store->Remove("b", fixture.error));
            CHECK(fixture.error == "Profile not found, or it can't be deleted");
            CHECK(fixture.store->Remove("a", fixture.error));
            CHECK(fixture.error.empty());
        }

        TEST_CASE("The largest size and the longest name are allowed, and one more isn't")
        {
            ProfileFixture fixture;
            const std::string text = ProfileText(SEGMENT);
            CHECK(fixture.Save("a", text + std::string(MAX_PROFILE_SIZE - text.size(), ' ')));
            CHECK_FALSE(fixture.Save("a", text + std::string(MAX_PROFILE_SIZE + 1U - text.size(), ' ')));
            CHECK(fixture.error == "This profile is larger than 10 KB");
            Furnace::Profile profile;
            CHECK(fixture.store->Load("a", profile, fixture.error));

            const std::size_t longest = Furnace::MAX_PROFILE_NAME_LEN - 5U;
            CHECK(fixture.Save(std::string(longest, 'n').c_str()));
            CHECK_FALSE(fixture.Save(std::string(longest + 1U, 'n').c_str()));
        }

        TEST_CASE("Nothing is left from the profile that was there before")
        {
            Furnace::Profile profile;
            ErrorText error("An old mistake");
            profile.description = "Old";
            profile.startTemp = 400.0F;
            profile.waitWithin = 50.0F;
            profile.segments.push_back({});
            REQUIRE(ParseProfile((R"({"unit":"C","segments":[)" + SEGMENT + "]}").c_str(), profile, error));
            CHECK(profile.description.empty());
            CHECK(profile.startTemp == 20.0F);
            CHECK_FALSE(profile.waitWithin.has_value());
            CHECK(profile.segments.size() == 1);
            CHECK(error.empty());

            error = "An old mistake";
            CHECK(CheckLimits(profile, 20.0F, 1200.0F, error));
            CHECK(error.empty());
        }

        TEST_CASE("A temperature on a limit is allowed, and the first step past one is named")
        {
            Furnace::Profile profile;
            ErrorText error;
            profile.startTemp = 20.0F;
            for (const float target : {20.0F, 1200.0F, 19.5F, 1200.5F})
            {
                profile.segments.push_back({target, std::chrono::hours(1), std::chrono::seconds(0)});
            }
            CHECK_FALSE(CheckLimits(profile, 20.0F, 1200.0F, error));
            CHECK(std::string(error.c_str()).rfind("Step 3 has a target of 19.5", 0) == 0);
            CHECK(CheckLimits(profile, 19.5F, 1200.5F, error));
            profile.startTemp = 19.0F;
            CHECK_FALSE(CheckLimits(profile, 19.5F, 1200.5F, error));
            CHECK(std::string(error.c_str()).rfind("The start temperature is 19", 0) == 0);
        }
    }
}
