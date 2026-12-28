#ifndef HEATTREATFURNACE_PANEL_PANEL_TEXT_HPP
#define HEATTREATFURNACE_PANEL_PANEL_TEXT_HPP

#include "Control/ControlTypes.hpp"
#include "Furnace/Profile/Profile.hpp"
#include "Panel/PanelScreen.hpp"

namespace HeatTreatFurnace::Panel
{
    using LineText = etl::string<40>;

    [[nodiscard]] float ToUnit(float aCelsius, Furnace::TempUnit aUnit);
    [[nodiscard]] float ToCelsius(float aTemp, Furnace::TempUnit aUnit);

    /// Whole degrees, without the unit. "--" if it isn't known
    void AppendDegrees(etl::istring& aText, float aCelsius, Furnace::TempUnit aUnit);
    /// The same, with the unit
    void AppendTemp(etl::istring& aText, float aCelsius, Furnace::TempUnit aUnit);
    /// The degree sign and letter
    void AppendUnit(etl::istring& aText, Furnace::TempUnit aUnit);

    /// Such as "2h 05m", or "2m 05s" for a short profile
    void AppendDuration(etl::istring& aText, std::uint32_t someSeconds, bool aWithSeconds = false);

    /// Write text over several lines, broken at spaces. The last line that fits takes no more. Returns how many there were
    std::uint32_t WriteLines(PanelScreen& aScreen, std::uint32_t aTop, const etl::string_view& aText);

    /// Shorter than the web page's, which has the same number. Says "furnace", like ToText
    [[nodiscard]] const char* ToShortText(Control::FaultCode aCode);
}

#endif // HEATTREATFURNACE_PANEL_PANEL_TEXT_HPP
