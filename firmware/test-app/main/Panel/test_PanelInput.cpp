#include <doctest/doctest.h>

#include "Panel/PanelInput.hpp"

#include <vector>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using namespace Panel;
    using Control::Millis;

    namespace
    {
        struct Hands
        {
            PanelInput input;
            PanelContacts contacts;

            Hands() { Wait(100ms); (void)input.Take(); }

            void Wait(Millis aTime)
            {
                for (Millis time{0}; time < aTime; time += 1ms)
                {
                    input.Sample(contacts, 1ms);
                }
            }

            /// Bounces for a while, as real contacts do
            void Move(bool& aContact, bool anIsClosed)
            {
                for (const bool isClosed : {anIsClosed, !anIsClosed, anIsClosed, !anIsClosed, anIsClosed})
                {
                    aContact = isClosed;
                    Wait(1ms);
                }
                Wait(50ms);
            }

            void Turn(bool anIsRight)
            {
                bool& first = anIsRight ? contacts.encoderA : contacts.encoderB;
                bool& second = anIsRight ? contacts.encoderB : contacts.encoderA;
                Move(first, true);
                Move(second, true);
                Move(first, false);
                Move(second, false);
            }
        };
    }

    TEST_SUITE("PanelInput")
    {
        TEST_CASE("Each press counts once, in spite of bounce")
        {
            Hands hands;
            hands.Move(hands.contacts.start, true);
            CHECK(hands.input.Take().isStartPressed);
            hands.Wait(10s);
            CHECK_FALSE(hands.input.Take().isStartPressed);
            hands.Move(hands.contacts.start, false);
            CHECK_FALSE(hands.input.Take().isStartPressed);
            hands.Move(hands.contacts.start, true);
            CHECK(hands.input.Take().isStartPressed);

            hands.Move(hands.contacts.knob, true);
            const PanelEvents events = hands.input.Take();
            CHECK(events.isKnobPressed);
            CHECK_FALSE(events.isStartPressed);
        }

        TEST_CASE("Interference is too short to count")
        {
            Hands hands;
            for (int i = 0; i < 1000; ++i)
            {
                hands.contacts.start = !hands.contacts.start;
                hands.contacts.stop = !hands.contacts.stop;
                hands.Wait(1ms + (i % 7) * 1ms);
            }
            const PanelEvents events = hands.input.Take();
            CHECK_FALSE(events.isStartPressed);
            CHECK_FALSE(events.isStopPressed);
        }

        TEST_CASE("A button that stays closed from startup is reported as stuck, until it opens")
        {
            struct Row
            {
                bool PanelContacts::* contact;
                Control::StuckButton button;
            };
            for (const Row& row : {Row{&PanelContacts::start, Control::StuckButton::Start}, Row{&PanelContacts::stop, Control::StuckButton::Stop},
                                   Row{&PanelContacts::knob, Control::StuckButton::Knob}})
            {
                Hands hands;
                hands.input = PanelInput{};
                hands.contacts.*row.contact = true;
                hands.Wait(2900ms);
                CHECK(hands.input.GetStuckButton() == Control::StuckButton::None);
                hands.Wait(200ms);
                CHECK(hands.input.GetStuckButton() == row.button);
                hands.Wait(60s);
                CHECK(hands.input.GetStuckButton() == row.button);
                hands.Move(hands.contacts.*row.contact, false);
                CHECK(hands.input.GetStuckButton() == Control::StuckButton::None);
            }
        }

        TEST_CASE("A button held at startup for a moment, or for long later on, isn't stuck")
        {
            Hands hands;
            hands.input = PanelInput{};
            hands.contacts.start = true;
            hands.Wait(2s);
            hands.Move(hands.contacts.start, false);
            hands.Wait(10s);
            CHECK(hands.input.GetStuckButton() == Control::StuckButton::None);
            hands.Move(hands.contacts.start, true);
            hands.Wait(60s);
            CHECK(hands.input.GetStuckButton() == Control::StuckButton::None);
        }

        TEST_CASE("A button stuck since startup does nothing until it has been let go")
        {
            PanelInput input;
            PanelContacts contacts;
            contacts.start = true;
            for (int i = 0; i < 1000; ++i)
            {
                input.Sample(contacts, 1ms);
            }
            CHECK_FALSE(input.Take().isStartPressed);
        }

        TEST_CASE("Stop wins over Start")
        {
            Hands hands;
            hands.Move(hands.contacts.stop, true);
            hands.Move(hands.contacts.start, true);
            const PanelEvents events = hands.input.Take();
            CHECK(events.isStopPressed);
            CHECK_FALSE(events.isStartPressed);
        }

        TEST_CASE("The knob counts clicks both ways")
        {
            Hands hands;
            for (int i = 0; i < 7; ++i)
            {
                hands.Turn(true);
            }
            CHECK(hands.input.Take().clicksRight == 7U);
            for (int i = 0; i < 3; ++i)
            {
                hands.Turn(false);
            }
            PanelEvents events = hands.input.Take();
            CHECK(events.clicksLeft == 3U);
            CHECK(events.clicksRight == 0U);

            // Nudged without reaching the next click
            hands.Move(hands.contacts.encoderA, true);
            hands.Move(hands.contacts.encoderA, false);
            events = hands.input.Take();
            CHECK(events.clicksLeft == 0U);
            CHECK(events.clicksRight == 0U);
        }
    }
}
