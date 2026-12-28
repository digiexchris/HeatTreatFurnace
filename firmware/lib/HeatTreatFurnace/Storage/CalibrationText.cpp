#include "Storage/CalibrationText.hpp"

#include "Text/Fields.hpp"

namespace HeatTreatFurnace::Storage
{
    void WriteCalibration(const Control::Calibration& aCalibration, etl::istring& aText)
    {
        aText.clear();
        Text::AddField(aText, "current_factor", aCalibration.factor);
        Text::AddField(aText, "normal_current", aCalibration.normalCurrent);
        Text::AddFlag(aText, "calibrated", aCalibration.isCalibrated);
        Text::Seal(aText);
    }

    bool ReadCalibration(const etl::string_view& aText, Control::Calibration& aCalibration)
    {
        Text::FieldReader reader(aText);
        reader.Read("current_factor", aCalibration.factor);
        reader.Read("normal_current", aCalibration.normalCurrent);
        reader.ReadFlag("calibrated", aCalibration.isCalibrated);
        const bool isWhole = Text::IsSealed(aText);
        return isWhole && reader.IsValid();
    }
}
