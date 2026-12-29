#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>

#include "../Storage/MemoryFileStore.hpp"
#include "Settings/PreferencesStore.hpp"
#include "Text/Fields.hpp"
#include "mocks/LogBackend.hpp"
#include "mocks/RecordingLog.hpp"

#include <fstream>
#include <memory>
#include <set>
#include <string>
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
            for (const auto sensor : {&Control::ControlConfig::kilnSensor, &Control::ControlConfig::caseSensor})
            {
                CHECK((config.*sensor).faultWindow == (expected.*sensor).faultWindow);
                CHECK((config.*sensor).faultLimit == (expected.*sensor).faultLimit);
                CHECK((config.*sensor).offset == (expected.*sensor).offset);
                CHECK((config.*sensor).chip == (expected.*sensor).chip);
                CHECK((config.*sensor).type == (expected.*sensor).type);
                CHECK((config.*sensor).averaging == (expected.*sensor).averaging);
                CHECK((config.*sensor).isMains50Hz == (expected.*sensor).isMains50Hz);
            }
            CHECK(config.ssrCheckFailLimit == expected.ssrCheckFailLimit);
            CHECK(config.noRiseTime == expected.noRiseTime);
            CHECK(config.isLidSwitchFitted == expected.isLidSwitchFitted);
            CHECK(config.lidOpenLimit == expected.lidOpenLimit);
        }

        TEST_CASE("Every control preference reaches its own setting, and only those wait for the heat to stop")
        {
            using Settings = Control::ControlSettings;
            struct Row
            {
                const char* name;
                const char* value;
                float expected;
                float (*read)(const Settings&);
            };
            const Row rows[] = {
                {"PID_Window", "321", 321.0F, [](const Settings& s) { return static_cast<float>(s.config.ssrWindow.count()); }},
                {"PID_Kp", "7", 7.0F, [](const Settings& s) { return s.pid.kp; }},
                {"PID_Ki", "8", 8.0F, [](const Settings& s) { return s.pid.ki; }},
                {"PID_Kd", "9", 9.0F, [](const Settings& s) { return s.pid.kd; }},
                {"PID_Integral_Limit", "11", 11.0F, [](const Settings& s) { return s.pid.integralMax; }},
                {"PID_Integral_Limit", "11", -11.0F, [](const Settings& s) { return s.pid.integralMin; }},
                {"PID_Temp_Threshold", "12", 12.0F, [](const Settings& s) { return s.config.bandWidth; }},
                {"PID_Band_Margin", "13", 13.0F, [](const Settings& s) { return s.config.bandMargin; }},
                {"Profile_Wait", "14", 14.0F, [](const Settings& s) { return s.config.profileWait; }},
                {"Low_Temp_Threshold", "150", 150.0F, [](const Settings& s) { return s.config.lowTempThreshold; }},
                {"Low_Temp_Max_Power", "16", 16.0F, [](const Settings& s) { return s.config.lowTempMaxPower; }},
                {"MIN_Temperature", "-17", -17.0F, [](const Settings& s) { return s.config.minKilnTemp; }},
                {"MAX_Temperature", "1018", 1018.0F, [](const Settings& s) { return s.config.maxKilnTemp; }},
                {"MAX_Temperature", "1018", 1018.0F, [](const Settings& s) { return s.config.maxTargetTemp; }},
                {"MAX_Housing_Temperature", "59", 59.0F, [](const Settings& s) { return s.config.maxCaseTemp; }},
                {"Thermal_Runaway", "20", 1200000.0F, [](const Settings& s) { return static_cast<float>(s.config.noRiseTime.count()); }},
                {"Main_Sensor_Chip", "1", 1.0F, [](const Settings& s) { return static_cast<float>(s.config.kilnSensor.chip); }},
                {"Main_Sensor_Type", "3", 3.0F, [](const Settings& s) { return static_cast<float>(s.config.kilnSensor.type); }},
                {"Main_Sensor_Offset", "-2.5", -2.5F, [](const Settings& s) { return s.config.kilnSensor.offset; }},
                {"Main_Sensor_Averaging", "2", 2.0F, [](const Settings& s) { return static_cast<float>(s.config.kilnSensor.averaging); }},
                {"Main_Sensor_Error_Count", "6", 6.0F, [](const Settings& s) { return static_cast<float>(s.config.kilnSensor.faultLimit); }},
                {"Main_Sensor_Error_Window", "22", 22000.0F, [](const Settings& s) { return static_cast<float>(s.config.kilnSensor.faultWindow.count()); }},
                {"Mains_Filter", "1", 1.0F, [](const Settings& s) { return s.config.kilnSensor.isMains50Hz ? 1.0F : 0.0F; }},
                {"Case_Sensor_Chip", "1", 1.0F, [](const Settings& s) { return static_cast<float>(s.config.caseSensor.chip); }},
                {"Case_Sensor_Type", "3", 3.0F, [](const Settings& s) { return static_cast<float>(s.config.caseSensor.type); }},
                {"Case_Sensor_Offset", "-2.5", -2.5F, [](const Settings& s) { return s.config.caseSensor.offset; }},
                {"Case_Sensor_Averaging", "2", 2.0F, [](const Settings& s) { return static_cast<float>(s.config.caseSensor.averaging); }},
                {"Case_Sensor_Error_Count", "6", 6.0F, [](const Settings& s) { return static_cast<float>(s.config.caseSensor.faultLimit); }},
                {"Case_Sensor_Error_Window", "22", 22000.0F, [](const Settings& s) { return static_cast<float>(s.config.caseSensor.faultWindow.count()); }},
                {"Mains_Filter", "1", 1.0F, [](const Settings& s) { return s.config.caseSensor.isMains50Hz ? 1.0F : 0.0F; }},
                {"Sensor_Stale_Time", "2300", 2300.0F, [](const Settings& s) { return static_cast<float>(s.config.maxReadingAge.count()); }},
                {"SSR_Switch_Time", "24", 24.0F, [](const Settings& s) { return static_cast<float>(s.config.ssrSwitchTime.count()); }},
                {"Contactor_Settle_Time", "255", 255.0F, [](const Settings& s) { return static_cast<float>(s.config.contactorSettleTime.count()); }},
                {"SSR_Check_Fail_Limit", "4", 4.0F, [](const Settings& s) { return static_cast<float>(s.config.ssrCheckFailLimit); }},
                {"Current_Off_Threshold", "0.7", 0.7F, [](const Settings& s) { return s.config.maxOffCurrent; }},
                {"Current_Min", "6", 6.0F, [](const Settings& s) { return s.config.minOnCurrent; }},
                {"Current_Max", "55", 55.0F, [](const Settings& s) { return s.config.maxOnCurrent; }},
                {"Current_Tolerance", "40", 0.4F, [](const Settings& s) { return s.config.currentTolerance; }},
                {"Lid_Switch_Fitted", "0", 0.0F, [](const Settings& s) { return s.config.isLidSwitchFitted ? 1.0F : 0.0F; }},
                {"Lid_Open_Limit", "10", 600000.0F, [](const Settings& s) { return static_cast<float>(s.config.lidOpenLimit.count()); }}};

            std::set<std::string> names;
            for (const Row& row : rows)
            {
                CAPTURE(row.name);
                names.insert(row.name);
                Preferences preferences;
                Preferences::ErrorText error;
                CHECK(row.read(preferences.GetControlSettings()) != doctest::Approx(row.expected));
                REQUIRE(preferences.Set(row.name, row.value, error));
                CHECK(row.read(preferences.GetControlSettings()) == doctest::Approx(row.expected));
            }
            for (const Definition& definition : Preferences::GetDefinitions())
            {
                CAPTURE(definition.name);
                CHECK(definition.isControl == (names.count(definition.name) > 0U));
            }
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
            for (const char* json : {R"({"Current_Min":70})", R"({"Current_Off_Threshold":"6"})", R"({"MIN_Temperature":90,"MAX_Temperature":80})",
                                     R"({"Main_Sensor_Type":1,"MAX_Temperature":761})", R"({"Main_Sensor_Type":5,"MAX_Temperature":401})",
                                     R"({"Main_Sensor_Type":6,"MAX_Temperature":1001})", R"({"Main_Sensor_Type":7})",
                                     R"({"Case_Sensor_Type":7,"Case_Sensor_Chip":1})"})
            {
                CAPTURE(json);
                Preferences preferences;
                Preferences::ErrorText error;
                CHECK_FALSE(preferences.ReadJson(json, error));
                CHECK_FALSE(error.empty());
            }
        }

        TEST_CASE("Every thermocouple type is allowed with a chip and a temperature limit that suit it")
        {
            for (const char* json : {R"({"Main_Sensor_Type":0})", R"({"Main_Sensor_Type":1,"MAX_Temperature":760})", R"({"Main_Sensor_Type":2})",
                                     R"({"Main_Sensor_Type":3})", R"({"Main_Sensor_Type":4})", R"({"Main_Sensor_Type":5,"MAX_Temperature":400})",
                                     R"({"Main_Sensor_Type":6,"MAX_Temperature":1000})", R"({"Main_Sensor_Type":7,"Main_Sensor_Chip":1})",
                                     R"({"Case_Sensor_Type":5})"})
            {
                CAPTURE(json);
                Preferences preferences;
                Preferences::ErrorText error;
                CHECK(preferences.ReadJson(json, error));
            }
        }

        TEST_CASE("Passwords are never written out, and an empty one means unchanged")
        {
            auto preferences = std::make_unique<Preferences>();
            Preferences::ErrorText error;
            CHECK(preferences->ReadJson(R"({"WiFi_Password":"hunter22","Auth_Password":"secret99","WiFi_SSID":"a\"b"})", error));
            etl::string<8192> json;
            preferences->WriteJson(json);
            CHECK(json.find("\"WiFi_SSID\":\"a\\\"b\"") != json.npos);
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

        TEST_CASE("The limits of each preference are allowed, and just past them isn't")
        {
            struct Row
            {
                const char* name;
                const char* below;
                const char* lowest;
                const char* highest;
                const char* above;
            };
            const Row rows[] = {
                {"PID_Window", "0", "1", "3600000", "3600001"},
                {"PID_Kp", "-0.1", "0", "1000", "2e9"},
                {"PID_Integral_Limit", "-0.1", "0", "1000", "2e9"},
                {"PID_Temp_Threshold", "0.9", "1", "500", "500.1"},
                {"Profile_Wait", "2.9", "3", "500", "500.1"},
                {"PID_Band_Margin", "-0.1", "0", "50", "50.1"},
                {"Low_Temp_Threshold", "-0.1", "0", "1200", "1200.1"},
                {"Low_Temp_Max_Power", "0.9", "1", "100", "100.1"},
                {"MIN_Temperature", "-40.1", "-40", "100", "100.1"},
                {"MAX_Temperature", "49.9", "50", "1200", "1200.1"},
                {"MAX_Housing_Temperature", "29.9", "30", "85", "85.1"},
                {"Thermal_Runaway", "-1", "0", "240", "241"},
                {"Main_Sensor_Chip", "-1", "0", "1", "2"},
                {"Main_Sensor_Type", "-1", "0", "7", "8"},
                {"Main_Sensor_Offset", "-25.1", "-25", "25", "25.1"},
                {"Main_Sensor_Averaging", "-1", "0", "2", "3"},
                {"Main_Sensor_Error_Count", "0", "1", "16", "17"},
                {"Main_Sensor_Error_Window", "0", "1", "600", "601"},
                {"Case_Sensor_Chip", "-1", "0", "1", "2"},
                {"Case_Sensor_Type", "-1", "0", "7", "8"},
                {"Case_Sensor_Offset", "-25.1", "-25", "25", "25.1"},
                {"Case_Sensor_Averaging", "-1", "0", "2", "3"},
                {"Case_Sensor_Error_Count", "0", "1", "16", "17"},
                {"Case_Sensor_Error_Window", "0", "1", "600", "601"},
                {"Mains_Filter", "-1", "0", "1", "2"},
                {"Sensor_Stale_Time", "499", "500", "10000", "10001"},
                {"SSR_Switch_Time", "-1", "0", "2000", "2001"},
                {"Contactor_Settle_Time", "49", "50", "5000", "5001"},
                {"SSR_Check_Fail_Limit", "0", "1", "20", "21"},
                {"Current_Off_Threshold", "0.09", "0.1", "100", "100.1"},
                {"Current_Min", "0.09", "0.1", "200", "200.1"},
                {"Current_Max", "0.9", "1", "200", "200.1"},
                {"Current_Tolerance", "4.9", "5", "90", "90.1"},
                {"Lid_Switch_Fitted", "-1", "0", "1", "2"},
                {"Lid_Open_Limit", "0", "1", "120", "121"},
                {"WiFi_Mode", "-1", "0", "3", "4"},
                {"WiFi_Retry_cnt", "-1", "0", "3600", "3601"},
                {"HTTP_Local_JS", "-1", "0", "1", "2"},
                {"LOG_Window", "-1", "0", "3600", "3601"},
                {"LOG_Files_Limit", "0", "1", "60", "61"},
                {"Run_Save_Interval", "9", "10", "3600", "3601"},
                {"Supply_Voltage", "0.9", "1", "500", "500.1"},
                {"DBG_Serial", "-1", "0", "1", "2"},
                {"DBG_Syslog", "-1", "0", "1", "2"},
                {"DBG_Syslog_Port", "0", "1", "65535", "65536"},
                {"Alarm_Timeout", "-1", "0", "3600", "3601"},
                {"Drift_Reminder", "-1", "0", "1", "2"},
                {"Panel_Timeout", "4", "5", "600", "601"},
                {"Panel_Unit", "-1", "0", "1", "2"},
                {"Equipment_Type", "-1", "0", "2", "3"}};
            Preferences preferences;
            Preferences::ErrorText error;
            for (const Row& row : rows)
            {
                CAPTURE(row.name);
                CHECK_FALSE(preferences.Set(row.name, row.below, error));
                CHECK(preferences.Set(row.name, row.lowest, error));
                CHECK(preferences.Set(row.name, row.highest, error));
                CHECK_FALSE(preferences.Set(row.name, row.above, error));
                CHECK(preferences.GetText(row.name) == row.highest); // What was refused changed nothing
            }
        }

        TEST_CASE("Text can be as long as its limit, and on one line")
        {
            for (const Definition& definition : Preferences::GetDefinitions())
            {
                if ((definition.kind == Kind::Text) || (definition.kind == Kind::Secret))
                {
                    CAPTURE(definition.name);
                    Preferences preferences;
                    Preferences::ErrorText error;
                    const auto longest = static_cast<std::size_t>(definition.max);
                    CHECK(preferences.Set(definition.name, std::string(longest, 'x').c_str(), error));
                    CHECK(preferences.Set(definition.name, "", error));
                    for (const char* text : {"a\nb", "a\rb", "a\tb", "a ", " a"})
                    {
                        CHECK_FALSE(preferences.Set(definition.name, text, error));
                    }
                }
            }
        }

        TEST_CASE("Each refusal names the preference, and equal limits contradict each other")
        {
            for (const auto& item : {std::pair{R"({"MAX_Temperature":5000})", "MAX_Temperature is out of range, or isn't valid"},
                                     {R"({"Nothing":1})", "There is no such preference: Nothing"},
                                     {R"({"WiFi_SSID":"x")", "The preferences aren't valid JSON"},
                                     {R"({"Current_Off_Threshold":6,"Current_Min":6})", "Current_Off_Threshold must be below Current_Min"},
                                     {R"({"Current_Min":60})", "Current_Min must be below Current_Max"},
                                     {R"({"MIN_Temperature":80,"MAX_Temperature":80})", "MIN_Temperature must be below MAX_Temperature"}})
            {
                CAPTURE(item.first);
                Preferences preferences;
                Preferences::ErrorText error;
                CHECK_FALSE(preferences.ReadJson(item.first, error));
                CHECK(error == item.second);
                Preferences unchanged;
                CHECK(unchanged.ReadJson("{}", error));
                CHECK(error.empty());
            }
        }

        TEST_CASE("A preference that isn't valid stops the rest from being read, and writing starts from nothing")
        {
            Preferences preferences;
            Preferences::ErrorText error;
            CHECK_FALSE(preferences.ReadJson(R"({"PID_Ki":"x","PID_Kp":7})", error));
            CHECK(preferences.GetNumber("PID_Kp") == 20.0F);

            etl::string<4096> text("PID_Kp = 9\n");
            preferences.WriteText(text);
            CHECK(text.find("PID_Kp = 9") == text.npos);
        }

        TEST_CASE("The log says when saved preferences can't be used")
        {
            RecordingLog log;
            MemoryFileStore files;
            PreferencesStore store(files, log.logger);
            store.Load();
            CHECK(log.Count("No saved preferences, so the defaults are used") == 1);
            CHECK(store.Save(Preferences{}));
            log.entries.clear();
            store.Load();
            CHECK(log.entries.empty());
            files.At(Folder::State, "config.conf") = "MAX_Temperature = 9999\nPID_Kp = 7\nUnknown = 1\n";
            store.Load();
            CHECK(log.Count("2 preferences aren't valid, so their defaults are used") == 1);
            files.At(Folder::State, "config.conf") = "Current_Min = 80\n";
            store.Load();
            CHECK(log.Count("All preferences reset to defaults: Current_Min must be below Current_Max") == 1);
        }
    }
}
