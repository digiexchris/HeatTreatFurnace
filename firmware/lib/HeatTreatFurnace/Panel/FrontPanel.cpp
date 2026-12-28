#include "Panel/FrontPanel.hpp"

#include "Communication/Messages.hpp"
#include "Text/Counting.hpp"

#include <etl/algorithm.h>
#include <etl/to_string.h>

#include <cmath>

namespace HeatTreatFurnace::Panel
{
    namespace
    {
        /// To the next multiple of the step in that direction, but not below zero
        [[nodiscard]] std::uint32_t MoveBySteps(std::uint32_t aNumber, std::uint32_t aStep, std::uint32_t aCount, bool anIsUp)
        {
            const std::uint32_t below = aNumber / aStep;
            const bool isBetween = (aNumber % aStep) != 0U;
            const std::uint32_t above = isBetween ? Text::Next(below) : below;
            const std::uint32_t moved = anIsUp ? Text::Add(below, aCount) : Text::Subtract(above, aCount);
            return Text::Multiply(moved, aStep);
        }

        /// How far one click moves along a profile, in seconds
        [[nodiscard]] std::uint32_t GetPointStep(std::uint32_t aLength)
        {
            constexpr std::uint32_t LONG = 7200U;
            constexpr std::uint32_t SHORT = 600U;
            std::uint32_t step = 5U;
            if (aLength >= LONG)
            {
                step = 300U;
            }
            else if (aLength >= SHORT)
            {
                step = 60U;
            }
            else
            {
                // Seconds matter in a very short profile
            }
            return step;
        }

        [[nodiscard]] std::uint32_t ToSeconds(Control::Millis aTime)
        {
            return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(aTime).count());
        }

        [[nodiscard]] std::uint32_t MoveRow(std::uint32_t aRow, std::uint32_t aCount, std::uint32_t aSteps, bool anIsDown)
        {
            const std::uint32_t last = Text::Subtract(aCount, 1U);
            return anIsDown ? etl::min(Text::Add(aRow, aSteps), last) : Text::Subtract(aRow, aSteps);
        }
    }

    FrontPanel::FrontPanel(const Services& someServices)
        : myServices(someServices)
    {
    }

    void FrontPanel::SetNetwork(const etl::string_view& aName, const etl::string_view& anAddress, const etl::string_view& aStatus)
    {
        myName.assign(aName.begin(), aName.end());
        myAddress.assign(anAddress.begin(), anAddress.end());
        myStatus.assign(aStatus.begin(), aStatus.end());
    }

    void FrontPanel::Handle(const PanelEvents& someEvents, Control::Millis aNow)
    {
        const bool isTurned = someEvents.clicksRight != someEvents.clicksLeft;
        const bool hasButton = someEvents.isStartPressed || someEvents.isStopPressed;
        const bool hasKnob = someEvents.isKnobPressed || isTurned;
        Update(aNow);
        // On a dimmed screen the knob only brightens it, because the operator couldn't see what it would do
        const bool isKnobUsed = hasKnob && (!IsDimmed());

        if (hasButton || hasKnob)
        {
            myInputTime = aNow;
        }

        if (someEvents.isStopPressed)
        {
            PrivStop();
        }
        else if (someEvents.isStartPressed)
        {
            PrivStart();
        }
        else if (isKnobUsed)
        {
            if (!myMessage.empty())
            {
                myMessage.clear();
            }
            else if (someEvents.isKnobPressed)
            {
                PrivPressKnob();
            }
            else
            {
                const bool isRight = someEvents.clicksRight > someEvents.clicksLeft;
                const std::uint32_t right = Text::Subtract(someEvents.clicksRight, someEvents.clicksLeft);
                const std::uint32_t left = Text::Subtract(someEvents.clicksLeft, someEvents.clicksRight);
                PrivTurn(isRight ? right : left, isRight);
            }
        }
        else
        {
            // Nothing to do
        }
    }

    void FrontPanel::Update(Control::Millis aNow)
    {
        myNow = aNow;
        mySnapshot = myServices.mailbox.GetSnapshot();
        if (mySnapshot.profileNumber != myPlanNumber)
        {
            myPlanNumber = mySnapshot.profileNumber;
            myServices.mailbox.GetProfile(myProfile);
            myPlan.Load(myProfile);
        }
        if (myIsStopWaiting)
        {
            PrivStop();
        }

        if (mySnapshot.fault != myFault)
        {
            myFault = mySnapshot.fault;
            if (myFault != Control::FaultCode::None)
            {
                myInputTime = aNow;
                myMessage.clear();
                PrivShow(View::Main);
            }
        }

        const Control::Millis timeout = std::chrono::seconds(std::lround(myServices.preferences.Get().GetNumber("Panel_Timeout")));
        const Control::Millis idle = aNow - myInputTime;
        if (PrivIsTooOld() || (idle.count() >= timeout.count()))
        {
            myMessage.clear();
            myView = View::Main;
        }
        if ((myView == View::Menu) || (myView == View::Mode))
        {
            PrivCheckItem();
        }
    }

    bool FrontPanel::IsDimmed() const
    {
        constexpr Control::Millis DIM_TIME = std::chrono::minutes(10);
        const Control::Millis idle = myNow - myInputTime;
        return idle.count() >= DIM_TIME.count();
    }

    bool FrontPanel::PrivIsTooOld() const
    {
        // Someone at the web page changed what the question is about
        const bool isAboutRun = (myView == View::Point) || (myView == View::Confirm);
        return isAboutRun && ((mySnapshot.profileNumber != myViewProfile) || (PrivIsActive() != myWasActive));
    }

    void FrontPanel::PrivShow(View aView)
    {
        myView = aView;
        myViewTime = myNow;
        myViewProfile = mySnapshot.profileNumber;
        myWasActive = PrivIsActive();
        if (aView == View::Menu)
        {
            Items items;
            PrivGetItems(items);
            myItem = items.front();
        }
    }

    // Input

    void FrontPanel::PrivPressKnob()
    {
        switch (myView)
        {
        case View::Main:
            PrivShow(View::Menu);
            break;
        case View::Menu:
        case View::Mode:
            PrivChoose(myItem);
            break;
        case View::Profiles:
            PrivChooseProfile();
            break;
        case View::Point:
            if (PrivIsActive())
            {
                PrivAsk();
            }
            else
            {
                if (myIsPointMoved)
                {
                    Control::Command jump;
                    jump.id = Control::CommandId::Jump;
                    jump.seconds = myPoint;
                    PrivSubmit(jump);
                }
                PrivShow(View::Main);
            }
            break;
        case View::Hold:
        case View::Confirm:
        case View::Info:
        default:
            PrivShow(View::Main);
            break;
        }
    }

    void FrontPanel::PrivTurn(std::uint32_t aCount, bool anIsRight)
    {
        constexpr std::uint32_t FAST_CLICK = 60U; ///< Milliseconds
        constexpr std::uint32_t FAST_FACTOR = 5U;
        const Control::Millis elapsed = myNow - myTurnTime;
        const Control::Millis fastest{Text::Multiply(aCount, FAST_CLICK)};
        const bool isFast = elapsed.count() < fastest.count();
        const std::uint32_t steps = isFast ? Text::Multiply(aCount, FAST_FACTOR) : aCount;
        myTurnTime = myNow;

        switch (myView)
        {
        case View::Main:
            PrivShow(View::Menu);
            break;
        case View::Menu:
        case View::Mode:
        {
            Items items;
            PrivGetItems(items);
            std::uint32_t row = 0U;
            std::uint32_t index = 0U;
            for (const Item item : items)
            {
                row = (item == myItem) ? index : row;
                index = Text::Next(index);
            }
            myItem = items.at(static_cast<std::size_t>(MoveRow(row, static_cast<std::uint32_t>(items.size()), aCount, anIsRight)));
            break;
        }
        case View::Profiles:
            myRow = MoveRow(myRow, Text::Next(static_cast<std::uint32_t>(myNames.size())), aCount, anIsRight);
            break;
        case View::Point:
            PrivTurnPoint(steps, anIsRight);
            break;
        case View::Hold:
            PrivTurnHold(steps, anIsRight);
            break;
        case View::Confirm:
        case View::Info:
        default:
            // Nothing to move
            break;
        }
    }

    void FrontPanel::PrivTurnPoint(std::uint32_t aCount, bool anIsRight)
    {
        const std::uint32_t length = PrivGetLength();
        const std::uint32_t moved = MoveBySteps(myPoint, GetPointStep(length), aCount, anIsRight);
        const std::uint32_t point = etl::min(moved, Text::Subtract(length, 1U)); // The end itself isn't a place to start from
        myIsPointMoved = myIsPointMoved || (point != myPoint);
        myPoint = point;
    }

    void FrontPanel::PrivTurnHold(std::uint32_t aCount, bool anIsRight)
    {
        constexpr std::uint32_t STEP = 5U; ///< Degrees, in either unit
        const Control::ControlConfig config = myServices.preferences.Get().GetControlSettings().config;
        const Furnace::TempUnit unit = PrivGetUnit();
        const auto lowest = static_cast<std::uint32_t>(std::ceil(ToUnit(config.minTargetTemp, unit)));
        const auto highest = static_cast<std::uint32_t>(std::floor(ToUnit(config.maxTargetTemp, unit)));
        const std::uint32_t moved = MoveBySteps(myHoldTemp, STEP, aCount, anIsRight);
        myHoldTemp = etl::max(lowest, etl::min(moved, highest));
    }

    void FrontPanel::PrivStart()
    {
        Control::Reply reply;
        if (!myMessage.empty())
        {
            myMessage.clear();
        }
        else if (mySnapshot.fault != Control::FaultCode::None)
        {
            reply.result = Control::Result::FaultActive;
        }
        else if (PrivIsActive())
        {
            if (myView == View::Confirm)
            {
                PrivConfirm();
            }
            else if ((myView == View::Point) || (myView == View::Hold))
            {
                PrivAsk();
            }
            else
            {
                PrivShow(View::Main);
            }
        }
        else if (!mySnapshot.readings.isK2Closed)
        {
            reply.result = Control::Result::SwitchedOffAtFurnace;
        }
        else if (!mySnapshot.isLidClosed)
        {
            reply.result = Control::Result::LidOpen;
        }
        else if (myView == View::Confirm)
        {
            PrivConfirm();
        }
        else if ((myView == View::Point) || (myView == View::Hold))
        {
            PrivAsk();
        }
        else if (PrivIsAllowed(Control::CommandId::Start))
        {
            myPoint = PrivGetPlace();
            myIsPointMoved = false;
            myView = View::Main;
            PrivAsk();
        }
        else
        {
            const bool isLoaded = myPlan.IsLoaded();
            PrivShow(View::Main);
            PrivShowMessage("NOT STARTED", isLoaded ? "Choose Profile or Manual under Mode in the menu first."
                                                    : "Load a profile or choose a temperature in the menu first.");
        }

        if (reply.result != Control::Result::Accepted)
        {
            PrivShow(View::Main);
            PrivRefuse(reply, Control::CommandId::Start);
        }
    }

    void FrontPanel::PrivStop()
    {
        Control::Command stop;
        stop.id = Control::CommandId::Stop;
        stop.ticket = TICKET;
        myFollowing.reset();
        myMessage.clear();
        PrivShow(View::Main);
        myIsStopWaiting = true; // Until there's room for it
        if (!mySent.full())
        {
            const bool isSubmitted = myServices.mailbox.Submit(stop);
            if (isSubmitted)
            {
                mySent.push(stop.id);
                myIsStopWaiting = false;
            }
        }
    }

    void FrontPanel::PrivChoose(Item anItem)
    {
        switch (anItem)
        {
        case Item::ClearFault:
            PrivSubmit(Control::CommandId::ClearFault);
            PrivShow(View::Main);
            break;
        case Item::Point:
            PrivShow(View::Point);
            myPoint = PrivGetPlace();
            myIsPointMoved = false;
            break;
        case Item::Load:
            PrivOpenProfiles();
            break;
        case Item::Clear:
            PrivSubmit(Control::CommandId::Clear);
            PrivShow(View::Main);
            break;
        case Item::Hold:
            PrivOpenHold();
            break;
        case Item::Mode:
            PrivShow(View::Mode);
            myItem = Item::ModeOff;
            if (mySnapshot.state != Control::State::Off)
            {
                myItem = PrivIsManual() ? Item::ModeManual : Item::ModeProfile;
            }
            break;
        case Item::Info:
            PrivShow(View::Info);
            break;
        case Item::ModeOff:
            PrivSubmit(Control::CommandId::Off);
            PrivShow(View::Main);
            break;
        case Item::ModeProfile:
            PrivSubmit(Control::CommandId::SelectProfile);
            PrivShow(View::Main);
            if (!myPlan.IsLoaded())
            {
                PrivOpenProfiles();
            }
            break;
        case Item::ModeManual:
            PrivSubmit(Control::CommandId::SelectManual);
            PrivOpenHold();
            break;
        case Item::Back:
        default:
            PrivShow(View::Main);
            break;
        }
    }

    void FrontPanel::PrivOpenProfiles()
    {
        myServices.profiles.ListNames(myNames);
        myRow = 0U;
        PrivShow(View::Profiles);
    }

    void FrontPanel::PrivCheckItem()
    {
        Items items;
        PrivGetItems(items);
        if (etl::find(items.begin(), items.end(), myItem) == items.end())
        {
            myItem = items.front();
        }
    }

    void FrontPanel::PrivOpenHold()
    {
        constexpr std::uint32_t FIRST_CELSIUS = 100U;
        constexpr std::uint32_t FIRST_FAHRENHEIT = 200U;
        const Furnace::TempUnit unit = PrivGetUnit();
        myHoldTemp = (unit == Furnace::TempUnit::Fahrenheit) ? FIRST_FAHRENHEIT : FIRST_CELSIUS;
        if (PrivIsManual() && mySnapshot.hasTarget)
        {
            myHoldTemp = static_cast<std::uint32_t>(std::lround(ToUnit(mySnapshot.targetTemp, unit)));
        }
        PrivShow(View::Hold);
    }

    void FrontPanel::PrivChooseProfile()
    {
        if (myRow < myNames.size())
        {
            const Control::ControlConfig config = myServices.preferences.Get().GetControlSettings().config;
            Storage::ErrorText error;
            bool isValid = myServices.profiles.Load(etl::string_view(myNames.at(myRow)), myProfile, error);
            if (isValid)
            {
                isValid = Storage::CheckLimits(myProfile, config.minTargetTemp, config.maxTargetTemp, error);
            }
            PrivShow(View::Main);
            if (isValid)
            {
                myFollowing.reset();
                bool isSubmitted = false;
                if (!mySent.full())
                {
                    isSubmitted = myServices.mailbox.SubmitLoad(TICKET, myProfile);
                }
                if (isSubmitted)
                {
                    mySent.push(Control::CommandId::Load);
                }
                else
                {
                    PrivShowMessage("NOT LOADED", "Too many commands are waiting. Try again.");
                }
            }
            else
            {
                PrivShowMessage("NOT LOADED", etl::string_view(error));
            }
        }
        else
        {
            PrivShow(View::Main);
        }
    }

    void FrontPanel::PrivAsk()
    {
        myIsHoldAsked = myView == View::Hold;
        PrivShow(View::Confirm);
    }

    void FrontPanel::PrivConfirm()
    {
        constexpr Control::Millis SHORTEST_CONFIRM{500}; // So that a bouncing or double press can't start the heat
        const Control::Millis shown = myNow - myViewTime;
        if (shown.count() >= SHORTEST_CONFIRM.count())
        {
            Control::Command first;
            Control::Command second;
            first.id = Control::CommandId::Start;
            if (myIsHoldAsked)
            {
                second.id = Control::CommandId::SetTemp;
                second.targetTemp = PrivGetHoldTarget();
                first.id = Control::CommandId::SelectManual;
                if (PrivIsManual())
                {
                    first = second;
                    second.id = Control::CommandId::None;
                }
            }
            else if (myIsPointMoved)
            {
                first.id = Control::CommandId::Jump;
                first.seconds = myPoint;
                second.id = PrivIsActive() ? Control::CommandId::None : Control::CommandId::Start;
            }
            else if (PrivIsActive())
            {
                first.id = Control::CommandId::None; // Already there
            }
            else
            {
                // Start from where it is
            }
            PrivShow(View::Main);
            if (first.id != Control::CommandId::None)
            {
                PrivSubmitBoth(first, second);
            }
        }
    }

    // Commands

    bool FrontPanel::PrivTrySubmit(Control::Command aCommand)
    {
        bool isSubmitted = false;
        aCommand.ticket = TICKET;
        myFollowing.reset();
        if (!mySent.full())
        {
            isSubmitted = myServices.mailbox.Submit(aCommand);
        }
        if (isSubmitted)
        {
            mySent.push(aCommand.id);
        }
        else
        {
            PrivShowMessage("NOT DONE", "Too many commands are waiting. Try again.");
        }
        return isSubmitted;
    }

    void FrontPanel::PrivSubmit(const Control::Command& aCommand)
    {
        PrivSubmitBoth(aCommand, Control::Command());
    }

    void FrontPanel::PrivSubmit(Control::CommandId anId)
    {
        Control::Command command;
        command.id = anId;
        PrivSubmit(command);
    }

    void FrontPanel::PrivSubmitBoth(const Control::Command& aFirst, const Control::Command& aSecond)
    {
        const bool isSubmitted = PrivTrySubmit(aFirst);
        if (isSubmitted && (aSecond.id != Control::CommandId::None))
        {
            myFollowing = aSecond;
        }
    }

    void FrontPanel::OnReply(const Control::Reply& aReply)
    {
        if ((aReply.ticket == TICKET) && (!mySent.empty()))
        {
            const Control::CommandId command = mySent.front();
            mySent.pop();
            const bool isAccepted = aReply.result == Control::Result::Accepted;
            if (!isAccepted)
            {
                myFollowing.reset();
                PrivRefuse(aReply, command);
            }
            else if (mySent.empty() && myFollowing.has_value())
            {
                const Control::Command following = *myFollowing;
                PrivSubmit(following);
            }
            else
            {
                // Done
            }
        }
    }

    void FrontPanel::PrivRefuse(const Control::Reply& aReply, Control::CommandId aCommand)
    {
        const bool isHeat = (aCommand == Control::CommandId::Start) || (aCommand == Control::CommandId::SetTemp) || (aCommand == Control::CommandId::Jump);
        etl::string<160> text;
        if (aReply.result == Control::Result::FaultActive)
        {
            text = "Fix the fault, then choose Clear fault in the menu.";
        }
        else if (aReply.result == Control::Result::FaultCausePresent)
        {
            text = "Error ";
            (void)etl::to_string(static_cast<std::uint16_t>(aReply.cause), text, true);
            (void)text.append(" is still there. Fix it, then clear the fault again.");
        }
        else
        {
            const Settings::Preferences& preferences = myServices.preferences.Get();
            const Control::ControlConfig config = preferences.GetControlSettings().config;
            Communication::AppendRefusal(text, aReply, aCommand, Communication::RefusalContext{mySnapshot, config.minTargetTemp, config.maxTargetTemp, preferences.GetEquipment()});
        }
        PrivShowMessage(isHeat ? "NOT STARTED" : "NOT DONE", etl::string_view(text));
    }

    void FrontPanel::PrivShowMessage(const char* aTitle, const etl::string_view& aText)
    {
        myMessageTitle = aTitle;
        myMessage.assign(aText.begin(), aText.end());
        myServices.logger.Log(Log::LogLevel::Info, "Panel", "{}: {}", aTitle, myMessage.c_str());
    }

    // State

    bool FrontPanel::PrivIsAllowed(Control::CommandId anId) const
    {
        return (mySnapshot.allowed & Control::ToBit(anId)) != 0U;
    }

    bool FrontPanel::PrivIsActive() const
    {
        const Control::State state = mySnapshot.state;
        return (state == Control::State::ProfileChecking) || (state == Control::State::ProfileRunning) || (state == Control::State::ProfilePaused) ||
               (state == Control::State::ManualChecking) || (state == Control::State::ManualHolding) || (state == Control::State::ManualPaused);
    }

    bool FrontPanel::PrivIsManual() const
    {
        const Control::State state = mySnapshot.state;
        return (state == Control::State::ManualIdle) || (state == Control::State::ManualChecking) || (state == Control::State::ManualHolding) ||
               (state == Control::State::ManualPaused);
    }

    void FrontPanel::PrivGetItems(Items& someItems) const
    {
        someItems.clear();
        if (myView == View::Mode)
        {
            someItems.push_back(Item::ModeOff);
            someItems.push_back(Item::ModeProfile);
            someItems.push_back(Item::ModeManual);
        }
        else
        {
            // The target of a hold can be changed while it heats, but not while it's paused
            const bool canHold = PrivIsActive() ? PrivIsAllowed(Control::CommandId::SetTemp) : PrivIsAllowed(Control::CommandId::SelectManual);
            const auto add = [&someItems](bool anIsOffered, Item anItem)
            {
                if (anIsOffered)
                {
                    someItems.push_back(anItem);
                }
            };
            add(PrivIsAllowed(Control::CommandId::ClearFault), Item::ClearFault);
            add(PrivIsAllowed(Control::CommandId::Jump), Item::Point);
            add(PrivIsAllowed(Control::CommandId::Load), Item::Load);
            add(PrivIsAllowed(Control::CommandId::Clear), Item::Clear);
            add(canHold, Item::Hold);
            add(PrivIsAllowed(Control::CommandId::SelectManual), Item::Mode);
            someItems.push_back(Item::Info);
        }
        someItems.push_back(Item::Back);
    }

    Furnace::TempUnit FrontPanel::PrivGetUnit() const
    {
        const bool isFahrenheit = myServices.preferences.Get().GetNumber("Panel_Unit") > 0.0F;
        return isFahrenheit ? Furnace::TempUnit::Fahrenheit : Furnace::TempUnit::Celsius;
    }

    std::uint32_t FrontPanel::PrivGetPlace() const
    {
        // A finished run starts again from the beginning
        const bool isFinished = mySnapshot.state == Control::State::ProfileCompleted;
        return isFinished ? 0U : ToSeconds(mySnapshot.profileElapsed);
    }

    std::uint32_t FrontPanel::PrivGetLength() const
    {
        return ToSeconds(mySnapshot.profileLength);
    }

    float FrontPanel::PrivGetTargetAt(std::uint32_t aTime) const
    {
        Control::ProfileRunner::Position position;
        const bool isFound = myPlan.FindTime(std::chrono::seconds(aTime), position);
        const float target = isFound ? myPlan.GetTargetAt(position) : 0.0F;
        return std::isfinite(target) ? target : 0.0F;
    }

    float FrontPanel::PrivGetHoldTarget() const
    {
        return ToCelsius(static_cast<float>(myHoldTemp), PrivGetUnit());
    }

    void FrontPanel::PrivAppendFor(etl::istring& aText, const char* aMessage) const
    {
        Text::AppendFor(aText, aMessage, myServices.preferences.Get().GetEquipment());
    }
}
