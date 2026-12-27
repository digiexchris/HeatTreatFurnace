#include "Storage/SafetyStorage.hpp"

#include "Text/Fields.hpp"

#include <cmath>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        constexpr const char* FILE_NAME = "safety";

        [[nodiscard]] Control::SensorError ReadSensorError(const Text::FieldReader& aReader, const char* aName)
        {
            std::int64_t value = 0;
            Control::SensorError error = Control::SensorError::None;
            if (aReader.ReadIfPresent(aName, value))
            {
                for (const Control::SensorError known : {Control::SensorError::OpenCircuit, Control::SensorError::ShortToGround, Control::SensorError::ShortToSupply})
                {
                    if (value == static_cast<std::int64_t>(known))
                    {
                        error = known;
                    }
                }
            }
            return error;
        }
    }

    SafetyStorage::SafetyStorage(IFileStore& aStore)
        : ISafetyStorage(),
          myStore(aStore)
    {
    }

    LoadResult SafetyStorage::Load(Control::SavedSafety& aSaved)
    {
        LoadResult result = LoadResult::Nothing;

        if (myStore.GetSize(Folder::State, FILE_NAME).has_value())
        {
            Control::SavedSafety saved;
            Control::FaultRecord& fault = saved.fault;
            std::uint16_t code = 0U;
            constexpr auto MAX_STATE = static_cast<std::uint32_t>(Control::State::Fault);
            std::uint32_t state = 0U;
            const bool isRead = ReadAll(myStore, Folder::State, FILE_NAME, myText);
            const etl::string_view text(myText);
            const bool isWhole = Text::IsSealed(text);

            Text::FieldReader reader(text);
            reader.ReadWhole("fault", code);
            reader.Read("time_ms", fault.timeMs);
            reader.ReadWhole("state", state);
            reader.ReadWhole("segment", fault.segment);
            reader.ReadWhole("self_test_step", fault.selfTestStep);
            reader.Read("target_temp", fault.targetTemp);
            reader.Read("kiln_temp", fault.readings.kilnTemp);
            reader.Read("case_temp", fault.readings.caseTemp);
            reader.Read("current", fault.readings.current);
            reader.ReadFlag("k1_closed", fault.readings.isK1Closed);
            reader.ReadFlag("k2_closed", fault.readings.isK2Closed);
            reader.ReadFlag("k1_commanded", fault.outputs.closeK1);
            reader.ReadFlag("ssr_commanded", fault.readings.ssr.isOn);
            reader.Read("current_zero", saved.calibration.zero);
            reader.Read("current_factor", saved.calibration.factor);
            reader.Read("normal_current", saved.calibration.normalCurrent);
            reader.ReadFlag("calibrated", saved.calibration.isCalibrated);
            fault.readings.kilnError = ReadSensorError(reader, "kiln_sensor_error");
            fault.readings.caseError = ReadSensorError(reader, "case_sensor_error");
            const bool isValid = isRead && isWhole && reader.IsValid() && (state <= MAX_STATE);

            if (isValid)
            {
                fault.code = static_cast<Control::FaultCode>(code);
                fault.state = (state <= MAX_STATE) ? static_cast<Control::State>(state) : Control::State::Fault;
                aSaved = saved;
            }
            result = isValid ? LoadResult::Loaded : LoadResult::Damaged;
        }

        return result;
    }

    bool SafetyStorage::Save(const Control::SavedSafety& aSaved)
    {
        const Control::FaultRecord& fault = aSaved.fault;
        myText.clear();
        Text::AddField(myText, "fault", static_cast<std::int64_t>(fault.code));
        Text::AddField(myText, "message", Control::ToText(fault.code));
        Text::AddField(myText, "time_ms", fault.timeMs);
        Text::AddField(myText, "state", static_cast<std::int64_t>(fault.state));
        Text::AddField(myText, "segment", static_cast<std::int64_t>(fault.segment));
        Text::AddField(myText, "self_test_step", static_cast<std::int64_t>(fault.selfTestStep));
        Text::AddField(myText, "target_temp", fault.targetTemp);
        // A fault may come from an impossible reading, which can't be written as a number
        Text::AddField(myText, "kiln_temp", std::isfinite(fault.readings.kilnTemp) ? fault.readings.kilnTemp : 0.0F);
        Text::AddField(myText, "case_temp", std::isfinite(fault.readings.caseTemp) ? fault.readings.caseTemp : 0.0F);
        Text::AddField(myText, "current", std::isfinite(fault.readings.current) ? fault.readings.current : 0.0F);
        Text::AddField(myText, "kiln_sensor_error", static_cast<std::int64_t>(fault.readings.kilnError));
        Text::AddField(myText, "case_sensor_error", static_cast<std::int64_t>(fault.readings.caseError));
        Text::AddFlag(myText, "k1_closed", fault.readings.isK1Closed);
        Text::AddFlag(myText, "k2_closed", fault.readings.isK2Closed);
        Text::AddFlag(myText, "k1_commanded", fault.outputs.closeK1);
        Text::AddFlag(myText, "ssr_commanded", fault.readings.ssr.isOn);
        Text::AddField(myText, "current_zero", aSaved.calibration.zero);
        Text::AddField(myText, "current_factor", aSaved.calibration.factor);
        Text::AddField(myText, "normal_current", aSaved.calibration.normalCurrent);
        Text::AddFlag(myText, "calibrated", aSaved.calibration.isCalibrated);
        Text::Seal(myText);
        return myStore.Write(Folder::State, FILE_NAME, etl::string_view(myText));
    }
}
