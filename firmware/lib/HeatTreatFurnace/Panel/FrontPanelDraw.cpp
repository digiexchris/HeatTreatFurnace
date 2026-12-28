// The screens of the front panel. frontend/docs/mockups/panel.html shows what they look like

#include "Communication/SnapshotConverter.hpp"
#include "Panel/FrontPanel.hpp"
#include "Text/Counting.hpp"

#include <etl/algorithm.h>
#include <etl/to_string.h>

#include <cmath>

namespace HeatTreatFurnace::Panel
{
    namespace
    {
        constexpr std::uint32_t UPPER_LINE = 47U;
        constexpr std::uint32_t LOWER_LINE = 56U;
        constexpr std::uint32_t ROW_HEIGHT = 12U;
        constexpr std::uint32_t FIRST_ROW = 16U;
        constexpr std::uint32_t ROWS = 4U; ///< Of a list that fit on the screen
        constexpr float NEAR = 25.0F; ///< °C. Closer than this counts as already there

        void DrawBar(PanelScreen& aScreen, const etl::string_view& aLeft, const etl::string_view& aRight, bool anIsAlert)
        {
            if (anIsAlert)
            {
                aScreen.Fill(0U, 0U, PanelScreen::WIDTH, 16U);
                aScreen.WriteCentered(4U, aLeft, false);
            }
            else
            {
                aScreen.Write(1U, 3U, aLeft);
                if (!aRight.empty())
                {
                    aScreen.WriteRight(3U, aRight);
                }
                aScreen.Fill(0U, 14U, PanelScreen::WIDTH, 1U);
            }
        }

        /// A knob and the word MENU, in the corner of every main screen
        void DrawMenuTag(PanelScreen& aScreen)
        {
            constexpr std::uint32_t LEFT = 93U;
            constexpr std::uint32_t TOP = 55U;
            constexpr std::uint32_t KNOB_LEFT = LEFT + 2U;
            constexpr std::uint32_t KNOB_SIZE = 7U;
            constexpr etl::array<std::uint32_t, KNOB_SIZE> KNOB{0x1CU, 0x22U, 0x41U, 0x49U, 0x41U, 0x22U, 0x1CU};
            aScreen.Fill(LEFT, TOP, 35U, 9U);
            aScreen.Write(LEFT + 10U, LOWER_LINE, "MENU", false);
            std::uint32_t top = LOWER_LINE;
            for (const std::uint32_t pixels : KNOB)
            {
                for (std::uint32_t column = 0U; column < KNOB_SIZE; ++column)
                {
                    if (((pixels >> column) & 1U) != 0U)
                    {
                        aScreen.Fill(Text::Add(KNOB_LEFT, column), top, 1U, 1U, false);
                    }
                }
                top = Text::Next(top);
            }
        }

        /// The first of the rows shown, with the selected one in view
        [[nodiscard]] std::uint32_t GetFirstRow(std::uint32_t aSelected, std::uint32_t aCount)
        {
            constexpr std::uint32_t ABOVE = 2U; ///< Rows shown before the selected one
            return etl::min(Text::Subtract(aSelected, ABOVE), Text::Subtract(aCount, ROWS));
        }

        void DrawRow(PanelScreen& aScreen, std::uint32_t aRow, const etl::string_view& aText, bool anIsSelected)
        {
            const std::uint32_t top = Text::Add(FIRST_ROW, Text::Multiply(aRow, ROW_HEIGHT));
            if (anIsSelected)
            {
                aScreen.Fill(0U, top, 124U, ROW_HEIGHT);
            }
            aScreen.Write(4U, Text::Add(top, 2U), aText, !anIsSelected);
        }

        /// Shows that a list has more rows, and where these are in it
        void DrawScrollBar(PanelScreen& aScreen, std::uint32_t aFirst, std::uint32_t aCount)
        {
            if (aCount > ROWS)
            {
                constexpr std::uint32_t TALL = 48U;
                const std::uint32_t height = (TALL * ROWS) / aCount;
                const std::uint32_t top = Text::Multiply(Text::Subtract(TALL, height), aFirst) / Text::Subtract(aCount, ROWS);
                aScreen.Fill(126U, Text::Add(FIRST_ROW, top), 2U, height);
            }
        }

        /// Profile names are file names
        [[nodiscard]] etl::string_view GetTitle(const etl::string_view& aName, std::size_t aLength)
        {
            constexpr std::size_t EXTENSION_SIZE = 5U;
            etl::string_view title = aName;
            if (title.ends_with(".json"))
            {
                title.remove_suffix(EXTENSION_SIZE);
            }
            return title.substr(0U, aLength);
        }

        [[nodiscard]] Control::Millis GetRampTime(const Furnace::ProfileSegment& aSegment)
        {
            return aSegment.rampTime;
        }

        /// The temperatures that a graph of a profile covers
        struct Range
        {
            float lowest;
            float highest;
        };

        [[nodiscard]] Range GetRange(const Furnace::Profile& aProfile)
        {
            Range range{aProfile.startTemp, aProfile.startTemp};
            for (const Furnace::ProfileSegment& segment : aProfile.segments)
            {
                range.lowest = etl::min(range.lowest, segment.target);
                range.highest = etl::max(range.highest, segment.target);
            }
            return range;
        }

        constexpr std::uint32_t GRAPH_LEFT = 2U;
        constexpr std::uint32_t GRAPH_WIDTH = 124U;
        constexpr std::uint32_t GRAPH_BOTTOM = 52U;

        /// How far down the screen a temperature is on the graph
        [[nodiscard]] std::uint32_t GetHeight(const Range& aRange, float aTemp)
        {
            constexpr float TALL = 26.0F;
            constexpr float SMALLEST = 1.0F;
            const float share = (aTemp - aRange.lowest) / etl::max(SMALLEST, aRange.highest - aRange.lowest);
            return Text::Subtract(GRAPH_BOTTOM, static_cast<std::uint32_t>(std::lround(share * TALL)));
        }
    }

    FrontPanel::Direction FrontPanel::PrivGetDirection(float aFrom, float aTo)
    {
        Direction direction = Direction::Level;
        if (aTo > aFrom)
        {
            direction = Direction::Up;
        }
        if (aTo < aFrom)
        {
            direction = Direction::Down;
        }
        return direction;
    }

    void FrontPanel::PrivDrawArrow(PanelScreen& aScreen, std::uint32_t aLeft, Direction aDirection)
    {
        constexpr std::uint32_t TOP = 35U;
        constexpr std::uint32_t TALL = 7U;
        constexpr std::uint32_t LAST = TALL - 1U;
        if (aDirection == Direction::Level)
        {
            aScreen.Fill(aLeft, TOP + 2U, 13U, 3U);
        }
        else
        {
            for (std::uint32_t row = 0U; row < TALL; ++row)
            {
                const std::uint32_t down = (aDirection == Direction::Up) ? row : Text::Subtract(LAST, row);
                aScreen.Fill(Text::Add(aLeft, Text::Subtract(LAST, row)), Text::Add(TOP, down), Text::Next(row * 2U), 1U);
            }
        }
    }

    void FrontPanel::Draw(PanelScreen& aScreen) const
    {
        aScreen.Clear();
        if (!myMessage.empty())
        {
            DrawBar(aScreen, etl::string_view(myMessageTitle), "", true);
            (void)WriteLines(aScreen, 19U, etl::string_view(myMessage));
        }
        else
        {
            switch (myView)
            {
            case View::Menu:
            case View::Mode:
                PrivDrawItems(aScreen);
                break;
            case View::Profiles:
                PrivDrawProfiles(aScreen);
                break;
            case View::Point:
                PrivDrawPoint(aScreen);
                break;
            case View::Hold:
                PrivDrawHold(aScreen);
                break;
            case View::Confirm:
                PrivDrawConfirm(aScreen);
                break;
            case View::Info:
                PrivDrawInfo(aScreen);
                break;
            case View::Main:
            default:
                PrivDrawMain(aScreen);
                break;
            }
        }

        if (IsDimmed())
        {
            // An OLED wears where it's lit, so move the edges about
            constexpr std::uint32_t PLACES = 4U;
            const auto minutes = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::minutes>(myNow).count());
            const std::uint32_t place = minutes % PLACES;
            aScreen.Shift(place % 2U, place / 2U);
        }
    }

    void FrontPanel::PrivDrawMain(PanelScreen& aScreen) const
    {
        if (mySnapshot.fault != Control::FaultCode::None)
        {
            PrivDrawFault(aScreen);
        }
        else
        {
            const Furnace::TempUnit unit = PrivGetUnit();
            MainText text;
            PrivDescribe(text);
            DrawBar(aScreen, etl::string_view(text.title), etl::string_view(text.right), text.isAlert);

            LineText temp;
            AppendDegrees(temp, mySnapshot.isValid ? mySnapshot.readings.kilnTemp : NAN, unit);
            const std::uint32_t end = aScreen.WriteLarge(2U, 17U, etl::string_view(temp));
            LineText degrees;
            AppendUnit(degrees, unit);
            aScreen.Write(end, 17U, etl::string_view(degrees));
            if (text.hasArrow)
            {
                PrivDrawArrow(aScreen, Text::Next(end), text.direction);
            }
            aScreen.Write(1U, UPPER_LINE, etl::string_view(text.upper).substr(0U, PanelScreen::LINE_LENGTH));
            aScreen.Write(1U, LOWER_LINE, etl::string_view(text.lower));
        }
        DrawMenuTag(aScreen);
    }

    void FrontPanel::PrivDrawFault(PanelScreen& aScreen) const
    {
        constexpr std::uint32_t TOP = 18U;
        const Control::FaultCode following = mySnapshot.followingFault;
        LineText title("FAULT ");
        (void)etl::to_string(static_cast<std::uint16_t>(mySnapshot.fault), title, true);
        if (following != Control::FaultCode::None)
        {
            (void)title.append(", ");
            (void)etl::to_string(static_cast<std::uint16_t>(following), title, true);
        }
        DrawBar(aScreen, etl::string_view(title), "", true);

        etl::string<80> text;
        PrivAppendFor(text, ToShortText(mySnapshot.fault));
        const Control::Readings& readings = mySnapshot.faultRecord.readings;
        const bool isKilnSensor = mySnapshot.fault == Control::FaultCode::KilnThermocouple;
        const bool isCaseSensor = mySnapshot.fault == Control::FaultCode::CaseThermocouple;
        const Control::SensorError caseError = isCaseSensor ? readings.caseError : Control::SensorError::None;
        const Control::SensorError error = isKilnSensor ? readings.kilnError : caseError;
        if (error != Control::SensorError::None)
        {
            (void)text.append(": ");
            (void)text.append(Control::ToText(error));
        }
        (void)WriteLines(aScreen, TOP, etl::string_view(text));

        if (Communication::IsPowerStuck(mySnapshot.fault) || Communication::IsPowerStuck(following))
        {
            aScreen.Write(1U, 36U, "SWITCH OFF AT THE");
            aScreen.Write(1U, 45U, "DISCONNECT NOW");
        }
        LineText temp("Now ");
        AppendTemp(temp, mySnapshot.readings.kilnTemp, PrivGetUnit());
        aScreen.Write(1U, LOWER_LINE, etl::string_view(temp));
    }

    void FrontPanel::PrivDescribe(MainText& aText) const
    {
        if (!mySnapshot.isValid)
        {
            aText.title = "STARTING";
        }
        else if (!mySnapshot.isLidClosed)
        {
            aText.title = "LID IS OPEN";
            aText.isAlert = true;
            aText.upper = PrivIsActive() ? "Close the lid to" : "Close the lid";
            aText.lower = PrivIsActive() ? "resume heating" : "before starting";
        }
        else if (!mySnapshot.readings.isK2Closed)
        {
            aText.title = "MAIN POWER IS OFF";
            aText.isAlert = true;
            aText.upper = "Press ON at the";
            PrivAppendFor(aText.lower, "furnace to heat");
        }
        else
        {
            switch (mySnapshot.state)
            {
            case Control::State::ProfileChecking:
            case Control::State::ManualChecking:
                aText.title = "TESTING";
                aText.upper = "Testing the power";
                aText.lower = "before heating";
                break;
            case Control::State::ProfilePaused:
            case Control::State::ManualPaused:
                aText.title = "PAUSED";
                aText.upper = "Lid closed. Heating";
                aText.lower = "resumes soon";
                break;
            case Control::State::ProfileRunning:
                PrivDescribeRun(aText);
                break;
            case Control::State::ManualHolding:
                PrivDescribeHold(aText);
                break;
            case Control::State::Off:
            case Control::State::ProfileEmpty:
            case Control::State::ProfileReady:
            case Control::State::ProfileStopped:
            case Control::State::ProfileCompleted:
            case Control::State::ManualIdle:
            case Control::State::Fault:
            default:
                PrivDescribeIdle(aText);
                break;
            }
        }
    }

    void FrontPanel::PrivDescribeRun(MainText& aText) const
    {
        const std::uint32_t place = PrivGetPlace();
        const float target = mySnapshot.targetTemp;
        Control::ProfileRunner::Position position;
        float end = target;
        if (myPlan.FindTime(std::chrono::seconds(place), position))
        {
            const Furnace::ProfileSegment& segment = myPlan.GetProfile().segments.at(position.segment);
            const bool isRamp = position.elapsed.count() < GetRampTime(segment).count();
            end = isRamp ? segment.target : target;
        }

        aText.hasArrow = true;
        aText.direction = PrivGetDirection(target, end);
        aText.title = "HOLDING";
        if (aText.direction == Direction::Up)
        {
            aText.title = "HEATING";
        }
        if (aText.direction == Direction::Down)
        {
            aText.title = "COOLING";
        }
        if (mySnapshot.isWaitingForTemperature)
        {
            aText.title = "CATCHING UP";
            aText.direction = PrivGetDirection(mySnapshot.readings.kilnTemp, target);
        }

        LineText step;
        (void)etl::to_string(mySnapshot.placeSegment, step);
        step.push_back('/');
        (void)etl::to_string(mySnapshot.segmentCount, step, true);
        constexpr std::size_t STEP_AND_SPACE = 6U;
        const bool hasRoom = Text::Add(Text::Add(aText.title.size(), step.size()), STEP_AND_SPACE) <= PanelScreen::LINE_LENGTH;
        aText.right = hasRoom ? "step " : "";
        (void)aText.right.append(step);

        aText.upper = "Target ";
        AppendTemp(aText.upper, target, PrivGetUnit());
        AppendDuration(aText.lower, Text::Subtract(PrivGetLength(), place));
        (void)aText.lower.append(" left");
    }

    void FrontPanel::PrivDescribeHold(MainText& aText) const
    {
        const float target = mySnapshot.targetTemp;
        const float kilnTemp = mySnapshot.readings.kilnTemp;
        aText.hasArrow = true;
        aText.title = "HOLDING";
        if (kilnTemp < (target - NEAR))
        {
            aText.title = "HEATING";
            aText.direction = Direction::Up;
        }
        if (kilnTemp > (target + NEAR))
        {
            aText.title = "COOLING";
            aText.direction = Direction::Down;
        }
        aText.right = "manual";
        aText.upper = "Target ";
        AppendTemp(aText.upper, target, PrivGetUnit());
        aText.lower = "STOP to end";
    }

    void FrontPanel::PrivDescribeIdle(MainText& aText) const
    {
        const std::uint32_t place = PrivGetPlace();
        const etl::string_view name = GetTitle(etl::string_view(mySnapshot.profileName), PanelScreen::LINE_LENGTH);
        LineText from("From the beginning");
        if (place > 0U)
        {
            from = "From ";
            AppendDuration(from, place);
            (void)from.append(", ");
            AppendTemp(from, PrivGetTargetAt(place), PrivGetUnit());
        }

        switch (mySnapshot.state)
        {
        case Control::State::ProfileReady:
            aText.title = "READY";
            AppendDuration(aText.right, PrivGetLength());
            aText.upper.assign(name.begin(), name.end());
            if (place > 0U)
            {
                aText.upper = from;
            }
            aText.lower = "START to begin";
            break;
        case Control::State::ProfileStopped:
            aText.title = "STOPPED";
            AppendDuration(aText.right, PrivGetLength());
            aText.upper = from;
            aText.lower = (place > 0U) ? "START to resume" : "START to begin";
            break;
        case Control::State::ProfileCompleted:
            aText.title = "FINISHED";
            AppendDuration(aText.right, PrivGetLength());
            aText.upper.assign(name.begin(), name.end());
            aText.lower = "START to repeat";
            break;
        case Control::State::ProfileEmpty:
            aText.title = "PROFILE";
            aText.upper = "Load a profile";
            aText.lower = "in the menu";
            break;
        case Control::State::ManualIdle:
            aText.title = "MANUAL";
            aText.upper = "Choose a temperature";
            aText.lower = "in the menu";
            break;
        case Control::State::Off:
        case Control::State::ProfileChecking:
        case Control::State::ProfileRunning:
        case Control::State::ProfilePaused:
        case Control::State::ManualChecking:
        case Control::State::ManualHolding:
        case Control::State::ManualPaused:
        case Control::State::Fault:
        default:
            aText.title = "OFF";
            aText.upper = "Turn or press the";
            aText.lower = "knob to choose";
            break;
        }
    }

    void FrontPanel::PrivDrawItems(PanelScreen& aScreen) const
    {
        const auto getName = [this](Item anItem)
        {
            const char* name = "Back";
            switch (anItem)
            {
            case Item::ClearFault:
                name = "Clear fault";
                break;
            case Item::Point:
                name = PrivIsActive() ? "Jump to a point" : "Choose start point";
                break;
            case Item::Load:
                name = "Load a profile";
                break;
            case Item::Clear:
                name = "Clear profile";
                break;
            case Item::Hold:
                name = PrivIsActive() ? "Change temperature" : "Hold a temperature";
                break;
            case Item::Mode:
                name = "Mode";
                break;
            case Item::Info:
                name = "Name and address";
                break;
            case Item::ModeOff:
                name = "Off";
                break;
            case Item::ModeProfile:
                name = "Profile";
                break;
            case Item::ModeManual:
                name = "Manual";
                break;
            case Item::Back:
            default:
                break;
            }
            return name;
        };

        Items items;
        PrivGetItems(items);
        std::uint32_t selected = 0U;
        std::uint32_t index = 0U;
        for (const Item item : items)
        {
            selected = (item == myItem) ? index : selected;
            index = Text::Next(index);
        }
        const auto count = static_cast<std::uint32_t>(items.size());
        const std::uint32_t first = GetFirstRow(selected, count);
        DrawBar(aScreen, (myView == View::Mode) ? "MODE" : "MENU", "", false);
        for (std::uint32_t row = 0U; row < ROWS; ++row)
        {
            const std::uint32_t shown = Text::Add(first, row);
            if (shown < count)
            {
                DrawRow(aScreen, row, getName(items.at(shown)), shown == selected);
            }
        }
        DrawScrollBar(aScreen, first, count);
    }

    void FrontPanel::PrivDrawProfiles(PanelScreen& aScreen) const
    {
        constexpr std::size_t LONGEST = 20U;
        const auto names = static_cast<std::uint32_t>(myNames.size());
        const std::uint32_t count = Text::Next(names);
        const std::uint32_t first = GetFirstRow(myRow, count);
        DrawBar(aScreen, "LOAD A PROFILE", "", false);
        for (std::uint32_t row = 0U; row < ROWS; ++row)
        {
            const std::uint32_t shown = Text::Add(first, row);
            if (shown < names)
            {
                DrawRow(aScreen, row, GetTitle(etl::string_view(myNames.at(shown)), LONGEST), shown == myRow);
            }
            if (shown == names)
            {
                DrawRow(aScreen, row, "Back", shown == myRow);
            }
        }
        DrawScrollBar(aScreen, first, count);
    }

    void FrontPanel::PrivDrawPoint(PanelScreen& aScreen) const
    {
        constexpr std::uint32_t HOUR = 3600U;
        const std::uint32_t length = PrivGetLength();
        const Furnace::Profile& profile = myPlan.GetProfile();

        LineText text(PrivIsActive() ? "Jump to " : "Start at ");
        AppendDuration(text, myPoint, length < HOUR);
        aScreen.Write(1U, 0U, etl::string_view(text));

        const float target = PrivGetTargetAt(myPoint);
        Control::ProfileRunner::Position position;
        if (myPlan.FindTime(std::chrono::seconds(myPoint), position))
        {
            const Furnace::ProfileSegment& segment = profile.segments.at(position.segment);
            const bool isDwell = position.elapsed.count() >= GetRampTime(segment).count();
            text.clear();
            AppendTemp(text, target, PrivGetUnit());
            const char* way = (segment.target < target) ? ", cooling" : ", heating";
            (void)text.append(isDwell ? ", dwell" : way);
            aScreen.Write(1U, 9U, etl::string_view(text));
            text.clear();
            (void)etl::to_string(Text::Next(position.segment), text);
            text.push_back('/');
            (void)etl::to_string(profile.segments.size(), text, true);
            aScreen.WriteRight(9U, etl::string_view(text));
        }

        constexpr std::uint32_t MARK_REACH = 2U; ///< Pixels on each side of the middle
        const Range range = GetRange(profile);
        constexpr std::uint32_t MIN_LAST = 1U;
        const std::uint32_t last = etl::max(Text::Subtract(length, 1U), MIN_LAST);
        std::uint32_t previous = GetHeight(range, profile.startTemp);
        for (std::uint32_t column = 0U; column < GRAPH_WIDTH; ++column)
        {
            // Join it to the one before
            const float share = static_cast<float>(column) / static_cast<float>(GRAPH_WIDTH - 1U);
            const std::uint32_t height = GetHeight(range, PrivGetTargetAt(static_cast<std::uint32_t>(share * static_cast<float>(last))));
            const std::uint32_t top = etl::min(previous, height);
            const std::uint32_t bottom = etl::max(previous, height);
            aScreen.Fill(Text::Add(GRAPH_LEFT, column), top, 1U, Text::Next(Text::Subtract(bottom, top)));
            previous = height;
        }

        const float place = static_cast<float>(myPoint) / static_cast<float>(last);
        const std::uint32_t x = Text::Add(GRAPH_LEFT, static_cast<std::uint32_t>(place * static_cast<float>(GRAPH_WIDTH - 1U)));
        const std::uint32_t y = GetHeight(range, target);
        for (std::uint32_t dot = 20U; dot < 54U; dot += 2U)
        {
            aScreen.Fill(x, dot, 1U, 1U);
        }
        aScreen.Fill(Text::Subtract(x, MARK_REACH), Text::Subtract(y, MARK_REACH), 5U, 5U);
        aScreen.Fill(Text::Subtract(x, 1U), Text::Subtract(y, 1U), 3U, 3U, false);
        aScreen.Write(1U, LOWER_LINE, PrivIsActive() ? "Knob or START: jump" : "Knob: set  START: run");
    }

    void FrontPanel::PrivDrawHold(PanelScreen& aScreen) const
    {
        const Furnace::TempUnit unit = PrivGetUnit();
        LineText temp;
        LineText degrees;
        (void)etl::to_string(myHoldTemp, temp);
        AppendUnit(degrees, unit);
        DrawBar(aScreen, "HOLD A TEMPERATURE", "", false);
        const std::uint32_t end = aScreen.WriteLarge(2U, 17U, etl::string_view(temp));
        aScreen.Write(end, 17U, etl::string_view(degrees));
        aScreen.Write(1U, UPPER_LINE, "Turn to change");
        aScreen.Write(1U, LOWER_LINE, PrivIsActive() ? "START to change it" : "START to heat");
    }

    void FrontPanel::PrivDrawConfirm(PanelScreen& aScreen) const
    {
        const Furnace::TempUnit unit = PrivGetUnit();
        const float target = myIsHoldAsked ? PrivGetHoldTarget() : PrivGetTargetAt(myPoint);
        const float kilnTemp = mySnapshot.readings.kilnTemp;
        LineText title;
        LineText first;
        LineText last;
        if (myIsHoldAsked)
        {
            title = "HOLD ";
            AppendTemp(title, target, unit);
            title.push_back('?');
            first = "Now ";
            AppendTemp(first, kilnTemp, unit);
        }
        else
        {
            const etl::string_view name = GetTitle(etl::string_view(mySnapshot.profileName), PanelScreen::LINE_LENGTH);
            first.assign(name.begin(), name.end());
            title = "START PROFILE?";
            if (myPoint > 0U)
            {
                title = "START FROM ";
                AppendDuration(title, myPoint);
                title.push_back('?');
            }
            if (PrivIsActive())
            {
                title = "JUMP TO HERE?";
            }
            AppendDuration(last, Text::Subtract(PrivGetLength(), myPoint));
            (void)last.append(" left to run");
        }

        LineText change("Already near ");
        if (target > (kilnTemp + NEAR))
        {
            change = "Heats to ";
        }
        const bool isCooling = target < (kilnTemp - NEAR);
        if (isCooling)
        {
            change = "Cools to ";
        }
        AppendTemp(change, target, unit);
        if (isCooling)
        {
            (void)change.append(" first");
        }

        DrawBar(aScreen, etl::string_view(title), "", true);
        aScreen.Write(1U, 19U, etl::string_view(first));
        aScreen.Write(1U, 28U, etl::string_view(change));
        aScreen.Write(1U, 37U, etl::string_view(last));
        aScreen.Fill(0U, 53U, PanelScreen::WIDTH, 1U);
        aScreen.Write(1U, LOWER_LINE, "START: yes");
        aScreen.WriteRight(LOWER_LINE, "Knob: no");
    }

    void FrontPanel::PrivDrawInfo(PanelScreen& aScreen) const
    {
        DrawBar(aScreen, "NAME AND ADDRESS", "", false);
        aScreen.Write(1U, 20U, etl::string_view(myName).substr(0U, PanelScreen::LINE_LENGTH));
        aScreen.Write(1U, 31U, etl::string_view(myAddress).substr(0U, PanelScreen::LINE_LENGTH));
        aScreen.Write(1U, 42U, etl::string_view(myStatus).substr(0U, PanelScreen::LINE_LENGTH));
        aScreen.Write(1U, LOWER_LINE, "Press the knob: back");
    }
}
