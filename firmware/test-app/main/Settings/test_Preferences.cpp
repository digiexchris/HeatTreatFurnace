#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>

#include "../Storage/MemoryFileStore.hpp"
#include "Settings/PreferencesStore.hpp"
#include "Text/Fields.hpp"
#include "mocks/LogBackend.hpp"

#include <fstream>
#include <memory>
#include <sstream>

namespace HeatTreatFurnace::Test
{
    using namespace Settings;
    using trompeloeil::_;

    TEST_SUITE("Preferences")
    {
        TEST_CASE("config.conf lists every preference, with the same defaults")
        {
            std::ifstream file(CONFIG_FILE);
            REQUIRE(file);
            std::stringstream text;
            text << file.rdbuf();
            const std::string config = text.str();

            etl::string_view rest(config.data(), config.size());
            etl::string_view name;
            etl::string_view value;
            const Preferences defaults;
            std::size_t count = 0;
            while (Text::TakeField(rest, name, value))
            {
                CAPTURE(std::string(name.data(), name.size()));
                Preferences copy;
                Preferences::ErrorText error;
                CHECK(copy.Set(name, value, error));
                CHECK(defaults.GetText(name) == value);
                ++count;
            }
            CHECK(count == Preferences::COUNT);
        }

        TEST_CASE("The defaults are valid, and match the control loop's")
        {
            const Preferences defaults;
            for (const Definition& definition : Preferences::GetDefinitions())
            {
                CAPTURE(definition.name);
                Preferences copy;
                Preferences::ErrorText error;
                CHECK(copy.Set(definition.name, definition.defaultValue, error));
            }
            Preferences::ErrorText error;
            CHECK(defaults.Check(error));

            const Control::ControlConfig expected;
            const Control::ControlConfig config = defaults.GetControlSettings().config;
            CHECK(config.ssrWindow == expected.ssrWindow);
            CHECK(config.ssrSwitchTime == expected.ssrSwitchTime);
            CHECK(config.contactorSettleTime == expected.contactorSettleTime);
            CHECK(config.maxReadingAge == expected.maxReadingAge);
            CHECK(config.maxTargetTemp == expected.maxTargetTemp);
            CHECK(config.minKilnTemp == expected.minKilnTemp);
            CHECK(config.maxKilnTemp == expected.maxKilnTemp);
            CHECK(config.maxCaseTemp == expected.maxCaseTemp);
            CHECK(config.bandWidth == expected.bandWidth);
            CHECK(config.bandMargin == expected.bandMargin);
            CHECK(config.profileWait == expected.profileWait);
            CHECK(config.lowTempThreshold == expected.lowTempThreshold);
            CHECK(config.lowTempMaxPower == expected.lowTempMaxPower);
            CHECK(config.maxOffCurrent == expected.maxOffCurrent);
            CHECK(config.minOnCurrent == expected.minOnCurrent);
            CHECK(config.maxOnCurrent == expected.maxOnCurrent);
            CHECK(config.currentTolerance == doctest::Approx(expected.currentTolerance));
            CHECK(config.sensorFaultWindow == expected.sensorFaultWindow);
            CHECK(config.sensorFaultLimit == expected.sensorFaultLimit);
            CHECK(config.ssrCheckFailLimit == expected.ssrCheckFailLimit);
            CHECK(config.noRiseTime == expected.noRiseTime);
        }

        TEST_CASE("Values out of range are refused, with the reason")
        {
            Preferences preferences;
            Preferences::ErrorText error;
            for (const auto& item : {std::pair{"MAX_Temperature", "1201"}, {"MAX_Temperature", "hot"}, {"MAX_Temperature", ""}, {"MAX_Temperature", "nan"},
                                              {"PID_Window", "5000.5"}, {"PID_Window", "0"}, {"SSR_Switch_Time", "-1"}, {"LOG_Files_Limit", "0"}, {"WiFi_SSID", "a\nMAX_Temperature = 5"},
                                              {"WiFi_SSID", " a"}, {"WiFi_SSID", "123456789012345678901234567890123"}, {"Nothing", "1"}})
            {
                const auto& name = item.first;
                const auto& value = item.second;
                CAPTURE(name);
                CAPTURE(value);
                error.clear();
                CHECK_FALSE(preferences.Set(name, value, error));
                CHECK_FALSE(error.empty());
            }
            CHECK(preferences.Set("MAX_Temperature", "1000", error));
            CHECK(preferences.GetControlSettings().config.maxTargetTemp == 1000.0F);
            CHECK(preferences.Set("Profile_Wait", "0", error));
            CHECK(preferences.Set("Profile_Wait", "3", error));
            CHECK_FALSE(preferences.Set("Profile_Wait", "2.9", error));
            CHECK_FALSE(preferences.Set("Profile_Wait", "-1", error));
            CHECK_FALSE(preferences.Set("PID_Temp_Threshold", "-1", error));
            CHECK(preferences.Set("PID_Temp_Threshold", "0", error));
            CHECK(preferences.GetControlSettings().config.bandWidth > 10000.0F);
        }

        TEST_CASE("Preferences that contradict each other are refused")
        {
            for (const char* json : {R"({"Current_Min":70})", R"({"Current_Off_Threshold":"6"})", R"({"MIN_Temperature":90,"MAX_Temperature":80})"})
            {
                CAPTURE(json);
                Preferences preferences;
                Preferences::ErrorText error;
                CHECK_FALSE(preferences.ReadJson(json, error));
                CHECK_FALSE(error.empty());
            }
        }

        TEST_CASE("Passwords are never written out, and an empty one means unchanged")
        {
            auto preferences = std::make_unique<Preferences>();
            Preferences::ErrorText error;
            CHECK(preferences->ReadJson(R"({"WiFi_Password":"hunter22","Auth_Password":"secret99","WiFi_SSID":"a\"b"})", error));
            etl::string<8192> json;
            preferences->WriteJson(json);
            CHECK(json.find("hunter22") == json.npos);
            CHECK(json.find("secret99") == json.npos);

            // What the page sends back when only looking
            CHECK(preferences->ReadJson(json, error));
            CHECK(preferences->GetText("WiFi_Password") == "hunter22");
            CHECK(preferences->GetText("WiFi_SSID") == "a\"b");
            CHECK_FALSE(preferences->ReadJson(R"({"WiFi_SSID":"x")", error));
        }

        TEST_CASE("Preferences survive a restart, and bad ones fall back to defaults")
        {
            MockLogBackend backend{Log::LogLevel::None};
            const auto allowLog = NAMED_ALLOW_CALL(backend, WriteLog(_, _, _));
            Log::LogService logger{&backend};
            MemoryFileStore files;
            Preferences changed;
            Preferences::ErrorText error;
            REQUIRE(changed.Set("MAX_Temperature", "900", error));
            REQUIRE(changed.Set("WiFi_Password", "a # b = c", error));
            {
                PreferencesStore store(files, logger);
                store.Load();
                CHECK(store.Save(changed));
            }
            PreferencesStore store(files, logger);
            store.Load();
            CHECK(store.Get().GetNumber("MAX_Temperature") == 900.0F);
            CHECK(store.Get().GetText("WiFi_Password") == "a # b = c");

            files.At(Folder::State, "config.conf") = "MAX_Temperature = 9999\nPID_Kp = 7\nUnknown = 1\n";
            store.Load();
            CHECK(store.Get().GetNumber("MAX_Temperature") == 1200.0F);
            CHECK(store.Get().GetNumber("PID_Kp") == 7.0F);

            files.At(Folder::State, "config.conf") = "Current_Min = 80\n";
            store.Load();
            CHECK(store.Get().GetNumber("Current_Min") == 5.0F);
        }
    }
}
