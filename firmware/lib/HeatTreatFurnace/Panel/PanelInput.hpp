#ifndef HEATTREATFURNACE_PANEL_PANEL_INPUT_HPP
#define HEATTREATFURNACE_PANEL_PANEL_INPUT_HPP

#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Panel
{
    /// What the operator did
    struct PanelEvents
    {
        std::uint32_t clicksRight = 0U; ///< Of the knob
        std::uint32_t clicksLeft = 0U;
        bool isKnobPressed = false;
        bool isStartPressed = false;
        bool isStopPressed = false;
    };

    /// The pins, with each contact true while it's closed
    struct PanelContacts
    {
        bool encoderA = false;
        bool encoderB = false;
        bool knob = false;
        bool start = false;
        bool stop = false;
    };

    /**
     * @brief Turns the panel's contacts into events, ignoring their bounce
     *
     * A contact that is closed at startup does nothing until it has opened, and one that stays closed gives one event. The first Sample only learns
     * where the contacts are.
     */
    class PanelInput
    {
    public:
        /// Call about every millisecond
        void Sample(const PanelContacts& someContacts, Control::Millis anElapsed);
        /// What happened since the last call
        [[nodiscard]] PanelEvents Take();

    private:
        class Button
        {
        public:
            /// Returns true once for each press
            bool Update(bool anIsClosed, Control::Millis anElapsed);
            [[nodiscard]] bool IsClosed() const;

        private:
            Control::Millis myTime{0}; ///< Since it last differed from the settled state
            bool myIsClosed = true; ///< Settled. Starts closed, so it must be seen open before a press counts
        };

        void PrivTurn(const PanelContacts& someContacts);

        PanelEvents myEvents;
        Button myKnob;
        Button myStart;
        Button myStop;
        std::uint32_t myEncoder = 0U; ///< Its two contacts, as a number that counts up when turned to the right
        std::uint32_t myQuartersRight = 0U; ///< Of a click, since the last rest position
        std::uint32_t myQuartersLeft = 0U;
        bool myIsReady = false;
    };
}

#endif // HEATTREATFURNACE_PANEL_PANEL_INPUT_HPP
