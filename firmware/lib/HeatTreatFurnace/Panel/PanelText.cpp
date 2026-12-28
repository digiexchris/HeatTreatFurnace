#include "Panel/PanelText.hpp"

#include "Panel/PanelFont.hpp"
#include "Text/Counting.hpp"

#include <etl/algorithm.h>
#include <etl/to_string.h>

#include <cmath>

namespace HeatTreatFurnace::Panel
{
    namespace
    {
        constexpr float FAHRENHEIT_PER_CELSIUS = 1.8F;
        constexpr float FREEZING = 32.0F; ///< In °F

        void AppendTwoDigits(etl::istring& aText, std::uint32_t aNumber)
        {
            constexpr std::uint32_t TWO_DIGITS = 10U;
            if (aNumber < TWO_DIGITS)
            {
                aText.push_back('0');
            }
            (void)etl::to_string(aNumber, aText, true);
        }

        /// The next word, with the spaces before it removed
        [[nodiscard]] etl::string_view TakeWord(etl::string_view& aText)
        {
            aText.remove_prefix(etl::min(aText.find_first_not_of(' '), aText.size()));
            const std::size_t space = aText.find(' ');
            const etl::string_view word = aText.substr(0U, etl::min(space, aText.size()));
            aText.remove_prefix(word.size());
            return word;
        }
    }

    float ToUnit(float aCelsius, Furnace::TempUnit aUnit)
    {
        return (aUnit == Furnace::TempUnit::Fahrenheit) ? ((aCelsius * FAHRENHEIT_PER_CELSIUS) + FREEZING) : aCelsius;
    }

    float ToCelsius(float aTemp, Furnace::TempUnit aUnit)
    {
        return (aUnit == Furnace::TempUnit::Fahrenheit) ? ((aTemp - FREEZING) / FAHRENHEIT_PER_CELSIUS) : aTemp;
    }

    void AppendDegrees(etl::istring& aText, float aCelsius, Furnace::TempUnit aUnit)
    {
        if (std::isfinite(aCelsius))
        {
            (void)etl::to_string(static_cast<std::int64_t>(std::llround(ToUnit(aCelsius, aUnit))), aText, true);
        }
        else
        {
            (void)aText.append("--");
        }
    }

    void AppendTemp(etl::istring& aText, float aCelsius, Furnace::TempUnit aUnit)
    {
        AppendDegrees(aText, aCelsius, aUnit);
        AppendUnit(aText, aUnit);
    }

    void AppendUnit(etl::istring& aText, Furnace::TempUnit aUnit)
    {
        aText.push_back(DEGREE);
        aText.push_back((aUnit == Furnace::TempUnit::Fahrenheit) ? 'F' : 'C');
    }

    void AppendDuration(etl::istring& aText, std::uint32_t someSeconds, bool aWithSeconds)
    {
        constexpr std::uint32_t SIXTY = 60U;
        const std::uint32_t minutes = someSeconds / SIXTY;
        const std::uint32_t hours = minutes / SIXTY;

        if (hours > 0U)
        {
            (void)etl::to_string(hours, aText, true);
            (void)aText.append("h ");
            AppendTwoDigits(aText, minutes % SIXTY);
            aText.push_back('m');
        }
        else
        {
            (void)etl::to_string(minutes, aText, true);
            aText.push_back('m');
            if (aWithSeconds)
            {
                aText.push_back(' ');
                AppendTwoDigits(aText, someSeconds % SIXTY);
                aText.push_back('s');
            }
        }
    }

    std::uint32_t WriteLines(PanelScreen& aScreen, std::uint32_t aTop, const etl::string_view& aText)
    {
        constexpr std::uint32_t SPACING = 9U;
        constexpr std::uint32_t LAST_TOP = PanelScreen::HEIGHT - 8U;
        constexpr char DEGREE_START = '\xC2'; // The degree sign is two bytes in UTF-8

        etl::string<200> text;
        for (const char letter : aText)
        {
            if (letter == '\xB0')
            {
                text.push_back(DEGREE);
            }
            else if (letter != DEGREE_START)
            {
                text.push_back(letter);
            }
            else
            {
                // The byte after it is the one that counts
            }
        }

        etl::string_view rest(text);
        etl::string_view word = TakeWord(rest);
        std::uint32_t top = aTop;
        std::uint32_t count = 0U;
        while ((!word.empty()) && (top <= LAST_TOP))
        {
            LineText line(word.begin(), word.end());
            word = TakeWord(rest);
            while ((!word.empty()) && (Text::Next(Text::Add(line.size(), word.size())) <= PanelScreen::LINE_LENGTH))
            {
                line.push_back(' ');
                (void)line.append(word.begin(), word.end());
                word = TakeWord(rest);
            }
            aScreen.Write(1U, top, etl::string_view(line));
            top = Text::Add(top, SPACING);
            count = Text::Next(count);
        }
        return count;
    }

    const char* ToShortText(Control::FaultCode aCode)
    {
        const char* text = "Unknown fault";
        switch (aCode)
        {
        case Control::FaultCode::KilnTooHot:
            text = "Furnace too hot";
            break;
        case Control::FaultCode::KilnTooCold:
            text = "Furnace too cold";
            break;
        case Control::FaultCode::CaseTooHot:
            text = "Case too hot";
            break;
        case Control::FaultCode::KilnNotHeating:
            text = "Furnace not heating";
            break;
        case Control::FaultCode::KilnThermocouple:
            text = "Furnace thermocouple";
            break;
        case Control::FaultCode::CaseThermocouple:
            text = "Case thermocouple";
            break;
        case Control::FaultCode::KilnReadingStale:
            text = "Furnace temperature not updating";
            break;
        case Control::FaultCode::CaseReadingStale:
            text = "Case temperature not updating";
            break;
        case Control::FaultCode::SsrStuckOn:
            text = "SSR stuck on";
            break;
        case Control::FaultCode::NoHeatingCurrent:
            text = "Not enough heating current";
            break;
        case Control::FaultCode::CurrentTooHigh:
            text = "Current too high";
            break;
        case Control::FaultCode::K1NotBlocking:
            text = "K1 is not blocking";
            break;
        case Control::FaultCode::CurrentSensorZero:
            text = "Current sensor reads wrong when off";
            break;
        case Control::FaultCode::K1DidNotClose:
            text = "K1 did not close";
            break;
        case Control::FaultCode::K1DidNotOpen:
            text = "K1 did not open";
            break;
        case Control::FaultCode::K2DidNotOpen:
            text = "K2 did not open";
            break;
        case Control::FaultCode::SavedDataDamaged:
            text = "Saved safety data is unreadable";
            break;
        case Control::FaultCode::StartButtonStuck:
            text = "START button is stuck";
            break;
        case Control::FaultCode::StopButtonStuck:
            text = "STOP button is stuck";
            break;
        case Control::FaultCode::KnobStuck:
            text = "Knob is stuck pressed";
            break;
        case Control::FaultCode::None:
        default:
            break;
        }
        return text;
    }
}
