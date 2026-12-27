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
            return R"({"description":"A test","segments":[)" + someSegments + "]}";
        }

        std::string GetError(const std::string& aText)
        {
            Furnace::Profile profile;
            ErrorText error;
            (void)ParseProfile(etl::string_view(aText.data(), aText.size()), profile, error);
            return error.c_str();
        }

        struct ProfileFixture
        {
            MemoryFileStore files;
            MockLogBackend backend{Log::LogLevel::None};
            std::unique_ptr<trompeloeil::expectation> allowLog = NAMED_ALLOW_CALL(backend, WriteLog(trompeloeil::_, trompeloeil::_, trompeloeil::_));
            Log::LogService logger{&backend};
            LastRunStore lastRuns{files, logger};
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
            REQUIRE(ParseProfile((R"({"start_temp":-5.5,"segments":[)" + SEGMENT + "]}").c_str(), profile, error));
            CHECK(profile.startTemp == doctest::Approx(-5.5F));
            CHECK_FALSE(ParseProfile((R"({"start_temp":"cold","segments":[)" + SEGMENT + "]}").c_str(), profile, error));
            CHECK(error.find("\"start_temp\"") == 0);
            REQUIRE(ParseProfile(text.c_str(), profile, error));
            REQUIRE(profile.segments.size() == 2);
            CHECK(profile.segments[1].target == doctest::Approx(500.0F));
            CHECK(profile.segments[1].rampTime == std::chrono::minutes(90));
            CHECK(profile.segments[1].dwellTime == std::chrono::seconds(310));
        }

        TEST_CASE("Mistakes are explained")
        {
            CHECK(GetError("hello").find("not valid JSON") != std::string::npos);
            CHECK(GetError("{}").find("no segments") != std::string::npos);
            CHECK(GetError(ProfileText(SEGMENT + R"(,{"target":"hot"})")).find("Segment 2: \"target\"") == 0);
            CHECK(GetError(ProfileText(R"({"target":5})")).find("Segment 1: needs") == 0);
            CHECK(GetError(ProfileText(R"({"target":5,"ramp_time":60})")).find("\"ramp_time\" must have") != std::string::npos);
            CHECK(GetError(ProfileText(R"({"target":5,"ramp_time":{"minuts":5}})")).find("\"ramp_time\" must have") != std::string::npos);
            CHECK(GetError(ProfileText(R"({"target":5,"ramp_time":{"minutes":-5}})")).find("\"ramp_time\" must have") != std::string::npos);
            CHECK(GetError(ProfileText(R"({"target":5,"ramp_time":{"minutes":1.5}})")).find("\"ramp_time\" must have") != std::string::npos);
            CHECK(GetError(ProfileText(R"({"target":5,"ramp_time":{"hours":1001}})")).find("\"ramp_time\" must have") != std::string::npos);

            std::string many = SEGMENT;
            for (std::size_t i = 1; i < Furnace::MAX_PROFILE_SEGMENTS; ++i)
            {
                many += "," + SEGMENT;
            }
            CHECK(GetError(ProfileText(many)).empty());
            CHECK(GetError(ProfileText(many + "," + SEGMENT)).find("more than 32") != std::string::npos);
        }

        TEST_CASE("The largest profile survives being written and read back")
        {
            Furnace::Profile profile;
            for (std::size_t i = 0; i < Furnace::MAX_PROFILE_SEGMENTS; ++i)
            {
                profile.segments.push_back({1199.875F, std::chrono::hours(1000), std::chrono::hours(999) + std::chrono::minutes(59) + std::chrono::seconds(59)});
            }
            etl::string<6000> text;
            WriteProfile(profile, text);
            REQUIRE_FALSE(text.is_truncated());

            Furnace::Profile copy;
            ErrorText error;
            REQUIRE(ParseProfile(text, copy, error));
            REQUIRE(copy.segments.size() == profile.segments.size());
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
            CHECK(fixture.Save("a"));

            fixture.files.isWorking = false;
            CHECK_FALSE(fixture.Save("a"));
            CHECK_FALSE(fixture.error.empty());
        }
    }
}
