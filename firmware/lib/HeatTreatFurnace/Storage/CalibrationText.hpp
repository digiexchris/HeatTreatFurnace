#ifndef HEATTREATFURNACE_STORAGE_CALIBRATION_TEXT_HPP
#define HEATTREATFURNACE_STORAGE_CALIBRATION_TEXT_HPP

#include "Control/ControlTypes.hpp"

#include <etl/string.h>
#include <etl/string_view.h>

namespace HeatTreatFurnace::Storage
{
    /// For a backup. The sensor's zero is left out, because it's measured at every start
    void WriteCalibration(const Control::Calibration& aCalibration, etl::istring& aText);
    /// Returns false if the text is damaged
    [[nodiscard]] bool ReadCalibration(const etl::string_view& aText, Control::Calibration& aCalibration);
}

#endif // HEATTREATFURNACE_STORAGE_CALIBRATION_TEXT_HPP
