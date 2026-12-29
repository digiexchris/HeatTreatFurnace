#include "Settings/Preferences.hpp"

#include "Furnace/Profile/Profile.hpp"
#include "Sensors/ThermocoupleCurve.hpp"
#include "Text/Counting.hpp"
#include "Text/Fields.hpp"
#include "Text/JsonReader.hpp"

#include <cmath>

namespace HeatTreatFurnace::Settings
{
    namespace
    {
        constexpr float NO_LIMIT = 1.0e9F;
        constexpr float MAX_TEXT = static_cast<float>(Preferences::MAX_VALUE);

        constexpr etl::array<Definition, Preferences::COUNT> DEFINITIONS{{
            {"WiFi_SSID", "", 0.0F, 32.0F, Kind::Text, false},
            {"WiFi_Password", "", 0.0F, MAX_TEXT, Kind::Secret, false},
            {"WiFi_Mode", "1", 0.0F, 3.0F, Kind::Whole, false},
            {"WiFi_Retry_cnt", "9", 0.0F, 3600.0F, Kind::Whole, false},
            {"HTTP_Local_JS", "1", 0.0F, 1.0F, Kind::Whole, false},
            {"Auth_Username", "admin", 0.0F, MAX_TEXT, Kind::Text, false},
            {"Auth_Password", "", 0.0F, MAX_TEXT, Kind::Secret, false},
            {"NTP_Server1", "0.pool.ntp.org", 0.0F, MAX_TEXT, Kind::Text, false},
            {"NTP_Server2", "1.pool.ntp.org", 0.0F, MAX_TEXT, Kind::Text, false},
            {"NTP_Server3", "2.pool.ntp.org", 0.0F, MAX_TEXT, Kind::Text, false},
            {"PID_Window", "100", 1.0F, 3600000.0F, Kind::Whole, true},
            {"PID_Kp", "20", 0.0F, NO_LIMIT, Kind::Real, true},
            {"PID_Ki", "0.2", 0.0F, NO_LIMIT, Kind::Real, true},
            {"PID_Kd", "0.1", 0.0F, NO_LIMIT, Kind::Real, true},
            {"PID_Temp_Threshold", "25", 1.0F, 500.0F, Kind::RealOrOff, true},
            {"Profile_Wait", "25", Furnace::MIN_WAIT_WITHIN, 500.0F, Kind::RealOrOff, true},
            {"Low_Temp_Threshold", "250", 0.0F, 1200.0F, Kind::Real, true},
            {"Low_Temp_Max_Power", "50", 1.0F, 100.0F, Kind::Real, true},
            {"LOG_Window", "10", 0.0F, 3600.0F, Kind::Whole, false},
            {"LOG_Files_Limit", "40", 1.0F, 60.0F, Kind::Whole, false},
            {"Run_Save_Interval", "60", 10.0F, 3600.0F, Kind::Whole, false},
            {"Supply_Voltage", "", 1.0F, 500.0F, Kind::OptionalReal, false},
            {"DBG_Serial", "1", 0.0F, 1.0F, Kind::Whole, false},
            {"DBG_Syslog", "0", 0.0F, 1.0F, Kind::Whole, false},
            {"DBG_Syslog_Srv", "", 0.0F, MAX_TEXT, Kind::Text, false},
            {"DBG_Syslog_Port", "514", 1.0F, 65535.0F, Kind::Whole, false},
            {"MIN_Temperature", "-10", -40.0F, 100.0F, Kind::Real, true},
            {"MAX_Temperature", "1200", 50.0F, 1200.0F, Kind::Real, true},
            {"MAX_Housing_Temperature", "70", 30.0F, 85.0F, Kind::Real, true},
            {"Thermal_Runaway", "15", 0.0F, 240.0F, Kind::Whole, true},
            {"Alarm_Timeout", "5", 0.0F, 3600.0F, Kind::Whole, false},
            {"Main_Sensor_Chip", "0", 0.0F, 1.0F, Kind::Whole, true},
            {"Main_Sensor_Type", "0", 0.0F, 7.0F, Kind::Whole, true},
            {"Main_Sensor_Offset", "0", -25.0F, 25.0F, Kind::Real, true},
            {"Main_Sensor_Averaging", "0", 0.0F, 2.0F, Kind::Whole, true},
            {"Main_Sensor_Error_Count", "5", 1.0F, 16.0F, Kind::Whole, true},
            {"Main_Sensor_Error_Window", "10", 1.0F, 600.0F, Kind::Whole, true},
            {"Case_Sensor_Chip", "0", 0.0F, 1.0F, Kind::Whole, true},
            {"Case_Sensor_Type", "0", 0.0F, 7.0F, Kind::Whole, true},
            {"Case_Sensor_Offset", "0", -25.0F, 25.0F, Kind::Real, true},
            {"Case_Sensor_Averaging", "0", 0.0F, 2.0F, Kind::Whole, true},
            {"Case_Sensor_Error_Count", "5", 1.0F, 16.0F, Kind::Whole, true},
            {"Case_Sensor_Error_Window", "10", 1.0F, 600.0F, Kind::Whole, true},
            {"Mains_Filter", "0", 0.0F, 1.0F, Kind::Whole, true},
            {"Sensor_Stale_Time", "2000", 500.0F, 10000.0F, Kind::Whole, true},
            {"SSR_Switch_Time", "20", 0.0F, 2000.0F, Kind::Whole, true},
            {"Contactor_Settle_Time", "250", 50.0F, 5000.0F, Kind::Whole, true},
            {"SSR_Check_Fail_Limit", "3", 1.0F, 20.0F, Kind::Whole, true},
            {"Current_Off_Threshold", "0.5", 0.1F, 100.0F, Kind::Real, true},
            {"Current_Min", "5", 0.1F, 200.0F, Kind::Real, true},
            {"Current_Max", "60", 1.0F, 200.0F, Kind::Real, true},
            {"Current_Tolerance", "30", 5.0F, 90.0F, Kind::Real, true},
            {"PID_Integral_Limit", "500", 0.0F, NO_LIMIT, Kind::Real, true},
            {"PID_Band_Margin", "2", 0.0F, 50.0F, Kind::Real, true},
            {"Lid_Switch_Fitted", "1", 0.0F, 1.0F, Kind::Whole, true},
            {"Lid_Open_Limit", "15", 1.0F, 120.0F, Kind::Whole, true},
            {"Drift_Reminder", "1", 0.0F, 1.0F, Kind::Whole, false},
            {"Panel_Timeout", "30", 5.0F, 600.0F, Kind::Whole, false},
            {"Panel_Unit", "0", 0.0F, 1.0F, Kind::Whole, false},
            {"Equipment_Type", "0", 0.0F, 2.0F, Kind::Whole, false},
        }};

        [[nodiscard]] std::size_t FindIndex(const etl::string_view& aName)
        {
            std::size_t found = DEFINITIONS.size();
            std::size_t index = 0U;

            for (const Definition& definition : DEFINITIONS)
            {
                if (aName == etl::string_view(definition.name))
                {
                    found = index;
                }
                index = Text::Next(index);
            }

            return found;
        }

        void SetError(Preferences::ErrorText& anError, const etl::string_view& aName, const char* aProblem)
        {
            anError.assign(aName.begin(), aName.end());
            (void)anError.append(aProblem);
        }

        [[nodiscard]] bool IsNumberValid(const Definition& aDefinition, const etl::string_view& aValue)
        {
            float number = 0.0F;
            const bool isNumber = Text::ToNumber(aValue, number);
            bool isValid = isNumber && (number >= aDefinition.min) && (number <= aDefinition.max);
            if (aDefinition.kind == Kind::OptionalReal)
            {
                isValid = isValid || aValue.empty();
            }
            if (aDefinition.kind == Kind::RealOrOff)
            {
                isValid = isValid || (isNumber && (number >= 0.0F) && (number <= 0.0F));
            }
            if (aDefinition.kind == Kind::Whole)
            {
                std::int64_t whole = 0;
                const bool isWhole = Text::ToNumber(aValue, whole);
                isValid = isValid && isWhole;
            }
            return isValid;
        }

        /// Text must survive being saved on one line, with the spaces around it removed
        [[nodiscard]] bool IsTextValid(const Definition& aDefinition, const etl::string_view& aValue)
        {
            const bool fits = static_cast<float>(aValue.size()) <= aDefinition.max;
            const bool isOneLine = aValue.find_first_of("\r\n\t") >= aValue.size();
            const bool isTrimmed = Text::Trim(aValue).size() == aValue.size();
            return fits && isOneLine && isTrimmed;
        }

        [[nodiscard]] bool IsNumber(Kind aKind)
        {
            return (aKind == Kind::Whole) || (aKind == Kind::Real) || (aKind == Kind::OptionalReal) || (aKind == Kind::RealOrOff);
        }
    }

    Preferences::Preferences()
        : myValues()
    {
        std::size_t index = 0U;
        for (const Definition& definition : DEFINITIONS)
        {
            myValues.at(index) = definition.defaultValue;
            index = Text::Next(index);
        }
    }

    const etl::array<Definition, Preferences::COUNT>& Preferences::GetDefinitions()
    {
        return DEFINITIONS;
    }

    etl::string_view Preferences::GetText(const etl::string_view& aName) const
    {
        const std::size_t index = FindIndex(aName);
        etl::string_view value;

        if (index < COUNT)
        {
            value = etl::string_view(myValues.at(index));
        }

        return value;
    }

    float Preferences::GetNumber(const etl::string_view& aName) const
    {
        float value = 0.0F;
        const bool isNumber = Text::ToNumber(GetText(aName), value);
        return isNumber ? value : 0.0F;
    }

    bool Preferences::Set(const etl::string_view& aName, const etl::string_view& aValue, ErrorText& anError)
    {
        const std::size_t index = FindIndex(aName);
        bool isValid = index < COUNT;

        if (isValid)
        {
            const Definition& definition = DEFINITIONS.at(index);
            isValid = IsNumber(definition.kind) ? IsNumberValid(definition, aValue) : IsTextValid(definition, aValue);
            if (isValid)
            {
                myValues.at(index).assign(aValue.begin(), aValue.end());
            }
            else
            {
                SetError(anError, aName, " is out of range, or isn't valid");
            }
        }
        else
        {
            anError = "There is no such preference: ";
            const etl::string_view name = aName.substr(0U, 40U);
            (void)anError.append(name.begin(), name.end());
        }

        return isValid;
    }

    bool Preferences::Check(ErrorText& anError) const
    {
        constexpr Sensors::ThermocoupleType TYPE_B = Sensors::ThermocoupleType::B;
        const Sensors::SensorConfig kiln = PrivGetSensor(true);
        const Sensors::SensorConfig housing = PrivGetSensor(false);
        bool isValid = false;

        if (GetNumber("Current_Off_Threshold") >= GetNumber("Current_Min"))
        {
            anError = "Current_Off_Threshold must be below Current_Min";
        }
        else if (GetNumber("Current_Min") >= GetNumber("Current_Max"))
        {
            anError = "Current_Min must be below Current_Max";
        }
        else if (GetNumber("MIN_Temperature") >= GetNumber("MAX_Temperature"))
        {
            anError = "MIN_Temperature must be below MAX_Temperature";
        }
        else if (GetNumber("MAX_Temperature") > Sensors::GetMaxTemp(kiln.type))
        {
            anError = "MAX_Temperature is above what the Main_Sensor_Type can measure";
        }
        else if ((kiln.type == TYPE_B) && (kiln.chip != Sensors::SensorChip::Max31856))
        {
            anError = "Main_Sensor_Type B needs a MAX31856";
        }
        else if (housing.type == TYPE_B)
        {
            anError = "Case_Sensor_Type can't be B, which can't measure a temperature as low as the case's";
        }
        else
        {
            isValid = true;
        }

        return isValid;
    }

    std::uint32_t Preferences::ReadText(const etl::string_view& aText)
    {
        etl::string_view rest = aText;
        etl::string_view name;
        etl::string_view value;
        ErrorText error;
        std::uint32_t failures = 0U;

        while (Text::TakeField(rest, name, value))
        {
            if (!Set(name, value, error))
            {
                failures = Text::Next(failures);
            }
        }

        return failures;
    }

    void Preferences::WriteText(etl::istring& aText) const
    {
        aText.clear();
        std::size_t index = 0U;
        for (const Definition& definition : DEFINITIONS)
        {
            Text::AddField(aText, definition.name, etl::string_view(myValues.at(index)));
            index = Text::Next(index);
        }
    }

    bool Preferences::ReadJson(const etl::string_view& aJson, ErrorText& anError)
    {
        Text::JsonReader reader(aJson);
        etl::string<40> name;
        etl::string<MAX_VALUE + 1U> value;
        anError.clear();
        bool isValid = reader.BeginObject();

        while (reader.NextKey(name))
        {
            etl::string_view number;
            if (reader.GetType() == Text::JsonReader::Type::Number)
            {
                isValid = reader.ReadNumberText(number);
                const etl::string_view kept = number.substr(0U, value.max_size());
                value.assign(kept.begin(), kept.end());
            }
            else
            {
                isValid = reader.ReadString(value);
            }

            const std::size_t index = FindIndex(etl::string_view(name));
            const bool isSecret = DEFINITIONS.at(etl::min(index, COUNT - 1U)).kind == Kind::Secret;
            const bool isKept = (index < COUNT) && value.empty() && isSecret;
            if (isValid && (!isKept))
            {
                isValid = Set(etl::string_view(name), etl::string_view(value), anError);
            }
            if (!isValid)
            {
                reader.Fail();
            }
        }

        const bool isFinished = reader.Finish();
        if (isValid && isFinished)
        {
            isValid = Check(anError);
        }
        else
        {
            isValid = false;
            if (anError.empty())
            {
                anError = "The preferences aren't valid JSON";
            }
        }

        return isValid;
    }

    void Preferences::WriteJson(etl::istring& aJson) const
    {
        aJson = "{";
        const char* separator = "";
        std::size_t index = 0U;

        for (const Definition& definition : DEFINITIONS)
        {
            (void)aJson.append(separator);
            Text::AppendJsonString(aJson, etl::string_view(definition.name));
            (void)aJson.append(":");
            const bool isEmpty = myValues.at(index).empty();
            if (IsNumber(definition.kind) && (!isEmpty))
            {
                (void)aJson.append(myValues.at(index));
            }
            else
            {
                Text::AppendJsonString(aJson, (definition.kind == Kind::Secret) ? etl::string_view() : etl::string_view(myValues.at(index)));
            }
            separator = ",";
            index = Text::Next(index);
        }

        (void)aJson.append("}");
    }

    Control::ControlSettings Preferences::GetControlSettings() const
    {
        using Control::Millis;
        constexpr float PERCENT = 100.0F;
        constexpr float ALWAYS_IN_BAND = 1.0e6F;
        const auto toMillis = [this](const etl::string_view& aName) { return Millis(std::lround(GetNumber(aName))); };
        const auto toCount = [this](const etl::string_view& aName) { return static_cast<std::uint32_t>(std::lround(GetNumber(aName))); };

        Control::ControlSettings settings;
        Control::ControlConfig& config = settings.config;
        config.ssrWindow = toMillis("PID_Window");
        config.ssrSwitchTime = toMillis("SSR_Switch_Time");
        config.contactorSettleTime = toMillis("Contactor_Settle_Time");
        config.maxReadingAge = toMillis("Sensor_Stale_Time");
        config.maxTargetTemp = GetNumber("MAX_Temperature");
        config.minKilnTemp = GetNumber("MIN_Temperature");
        config.maxKilnTemp = GetNumber("MAX_Temperature");
        config.maxCaseTemp = GetNumber("MAX_Housing_Temperature");
        const float band = GetNumber("PID_Temp_Threshold");
        config.bandWidth = (band <= 0.0F) ? ALWAYS_IN_BAND : band;
        config.bandMargin = GetNumber("PID_Band_Margin");
        config.profileWait = GetNumber("Profile_Wait");
        config.lowTempThreshold = GetNumber("Low_Temp_Threshold");
        config.lowTempMaxPower = GetNumber("Low_Temp_Max_Power");
        config.maxOffCurrent = GetNumber("Current_Off_Threshold");
        config.minOnCurrent = GetNumber("Current_Min");
        config.maxOnCurrent = GetNumber("Current_Max");
        config.currentTolerance = GetNumber("Current_Tolerance") / PERCENT;
        config.kilnSensor = PrivGetSensor(true);
        config.caseSensor = PrivGetSensor(false);
        config.ssrCheckFailLimit = toCount("SSR_Check_Fail_Limit");
        config.noRiseTime = std::chrono::minutes(std::lround(GetNumber("Thermal_Runaway")));
        config.isLidSwitchFitted = GetNumber("Lid_Switch_Fitted") > 0.0F;
        config.lidOpenLimit = std::chrono::minutes(std::lround(GetNumber("Lid_Open_Limit")));

        settings.pid.kp = GetNumber("PID_Kp");
        settings.pid.ki = GetNumber("PID_Ki");
        settings.pid.kd = GetNumber("PID_Kd");
        settings.pid.integralMin = -GetNumber("PID_Integral_Limit");
        settings.pid.integralMax = GetNumber("PID_Integral_Limit");
        return settings;
    }

    Sensors::SensorConfig Preferences::PrivGetSensor(bool anIsKiln) const
    {
        const auto toNumber = [this, anIsKiln](const char* aKilnName, const char* aCaseName) { return GetNumber(anIsKiln ? aKilnName : aCaseName); };
        // The limits keep these within each list
        const auto toChoice = [&toNumber](const char* aKilnName, const char* aCaseName) { return static_cast<std::uint8_t>(std::lround(toNumber(aKilnName, aCaseName))); };

        Sensors::SensorConfig sensor;
        sensor.chip = static_cast<Sensors::SensorChip>(toChoice("Main_Sensor_Chip", "Case_Sensor_Chip"));
        sensor.type = static_cast<Sensors::ThermocoupleType>(toChoice("Main_Sensor_Type", "Case_Sensor_Type"));
        sensor.averaging = static_cast<Sensors::Averaging>(toChoice("Main_Sensor_Averaging", "Case_Sensor_Averaging"));
        sensor.offset = toNumber("Main_Sensor_Offset", "Case_Sensor_Offset");
        sensor.faultLimit = static_cast<std::uint32_t>(std::lround(toNumber("Main_Sensor_Error_Count", "Case_Sensor_Error_Count")));
        sensor.faultWindow = std::chrono::seconds(std::lround(toNumber("Main_Sensor_Error_Window", "Case_Sensor_Error_Window")));
        sensor.isMains50Hz = GetNumber("Mains_Filter") > 0.0F;
        return sensor;
    }

    Text::Equipment Preferences::GetEquipment() const
    {
        Text::Equipment equipment = Text::Equipment::Furnace;
        const etl::string_view value = GetText("Equipment_Type");
        if (value == "1")
        {
            equipment = Text::Equipment::Kiln;
        }
        if (value == "2")
        {
            equipment = Text::Equipment::Oven;
        }
        return equipment;
    }

    bool Preferences::HasSameControlSettings(const Preferences& anOther) const
    {
        bool isSame = true;
        std::size_t index = 0U;

        for (const Definition& definition : DEFINITIONS)
        {
            const bool isEqual = myValues.at(index) == anOther.myValues.at(index);
            isSame = isSame && ((!definition.isControl) || isEqual);
            index = Text::Next(index);
        }

        return isSame;
    }
}
