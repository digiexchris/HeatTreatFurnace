#include "Panel/PanelInput.hpp"

#include "Text/Counting.hpp"

namespace HeatTreatFurnace::Panel
{
    namespace
    {
        constexpr std::uint32_t POSITIONS = 4U; ///< Of the encoder's contacts, in one click
        constexpr std::uint32_t REST = 0U; ///< Both contacts open

        [[nodiscard]] std::uint32_t GetPosition(const PanelContacts& someContacts)
        {
            // Turning right closes A first: open, A, both, B
            std::uint32_t position = REST;
            if (someContacts.encoderA)
            {
                position = someContacts.encoderB ? 2U : 1U;
            }
            else if (someContacts.encoderB)
            {
                position = 3U;
            }
            else
            {
                // At rest
            }
            return position;
        }

        /// Add a move one way, or take back one the other way
        void Move(std::uint32_t& aForward, std::uint32_t& aBackward)
        {
            if (aBackward > 0U)
            {
                aBackward = Text::Subtract(aBackward, 1U);
            }
            else
            {
                aForward = Text::Next(aForward);
            }
        }
    }

    void PanelInput::Sample(const PanelContacts& someContacts, Control::Millis anElapsed)
    {
        if (!myIsReady)
        {
            myEncoder = GetPosition(someContacts);
            myIsReady = true;
        }
        PrivTurn(someContacts);
        myStartupTime += anElapsed;

        const bool isKnobPressed = myKnob.Update(someContacts.knob, anElapsed);
        const bool isStartPressed = myStart.Update(someContacts.start, anElapsed);
        const bool isStopPressed = myStop.Update(someContacts.stop, anElapsed);
        myEvents.isKnobPressed = myEvents.isKnobPressed || isKnobPressed;
        // Stop wins if both are held
        myEvents.isStartPressed = (myEvents.isStartPressed || isStartPressed) && (!someContacts.stop) && (!myStop.IsClosed());
        myEvents.isStopPressed = myEvents.isStopPressed || isStopPressed;
    }

    PanelEvents PanelInput::Take()
    {
        const PanelEvents events = myEvents;
        const PanelEvents none;
        myEvents = none;
        return events;
    }

    Control::StuckButton PanelInput::GetStuckButton() const
    {
        // Before this, it may only be held for a moment
        constexpr Control::Millis STUCK_TIME{3000};
        const bool isLongEnough = myStartupTime.count() >= STUCK_TIME.count();
        Control::StuckButton button = Control::StuckButton::None;

        if (isLongEnough && (!myStart.HasOpened()))
        {
            button = Control::StuckButton::Start;
        }
        else if (isLongEnough && (!myStop.HasOpened()))
        {
            button = Control::StuckButton::Stop;
        }
        else if (isLongEnough && (!myKnob.HasOpened()))
        {
            button = Control::StuckButton::Knob;
        }
        else
        {
            // Not stuck
        }

        return button;
    }

    void PanelInput::PrivTurn(const PanelContacts& someContacts)
    {
        constexpr std::uint32_t MOST_OF_A_CLICK = 2U;
        constexpr std::uint32_t LAST = POSITIONS - 1U;
        const std::uint32_t position = GetPosition(someContacts);
        const std::uint32_t change = Text::Subtract(Text::Add(position, POSITIONS), myEncoder) % POSITIONS;
        if (change == 1U)
        {
            Move(myQuartersRight, myQuartersLeft);
        }
        else if (change == LAST)
        {
            Move(myQuartersLeft, myQuartersRight);
        }
        else
        {
            // Not moved, or a step was missed, which leaves the direction unknown
        }
        myEncoder = position;

        // Bounce moves back and forth by a quarter, so it cancels out before the knob comes to rest
        if (position == REST)
        {
            if (myQuartersRight >= MOST_OF_A_CLICK)
            {
                myEvents.clicksRight = Text::Next(myEvents.clicksRight);
            }
            if (myQuartersLeft >= MOST_OF_A_CLICK)
            {
                myEvents.clicksLeft = Text::Next(myEvents.clicksLeft);
            }
            myQuartersRight = 0U;
            myQuartersLeft = 0U;
        }
    }

    bool PanelInput::Button::Update(bool anIsClosed, Control::Millis anElapsed)
    {
        constexpr Control::Millis SETTLE_TIME{20};
        bool isPressed = false;
        if (anIsClosed == myIsClosed)
        {
            myTime = Control::Millis{0};
        }
        else
        {
            myTime += anElapsed;
            if (myTime.count() >= SETTLE_TIME.count())
            {
                myTime = Control::Millis{0};
                myIsClosed = anIsClosed;
                isPressed = anIsClosed;
                myHasOpened = myHasOpened || (!anIsClosed);
            }
        }
        return isPressed;
    }

    bool PanelInput::Button::HasOpened() const
    {
        return myHasOpened;
    }

    bool PanelInput::Button::IsClosed() const
    {
        return myIsClosed;
    }
}
