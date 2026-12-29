#include <doctest/doctest.h>

#include "Panel/PanelInput.hpp"

#include <algorithm>
#include <cstdlib>
#include <random>
#include <string>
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

        TEST_CASE("The knob counts right with random bounce, read at any moment")
        {
            // An EC11's datasheet gives up to 3 ms of bounce at each change. This is up to 5, in steps of 0.1 ms, read every 1 ms
            std::mt19937 random(1U);
            const auto pick = [&random](int aMin, int aMax) { return std::uniform_int_distribution<int>(aMin, aMax)(random); };
            for (const int restTime : {500, 60}) // From slow to 40 clicks a second, in 0.1 ms
            {
                CAPTURE(restTime);
                PanelInput input;
                PanelContacts contacts;
                int time = 0;
                const auto wait = [&](int aTime)
                {
                    for (int i = 0; i < aTime; ++i)
                    {
                        ++time;
                        if (time % 10 == 0)
                        {
                            input.Sample(contacts, 1ms);
                        }
                    }
                };
                const auto move = [&](bool& aContact, bool anIsClosed)
                {
                    for (int left = pick(0, 50); left > 0;)
                    {
                        const int part = std::min(left, pick(1, 15));
                        aContact = !aContact;
                        wait(part);
                        left -= part;
                    }
                    aContact = anIsClosed;
                    wait(pick(restTime / 2, restTime));
                };
                wait(1000);
                (void)input.Take();
                for (int turn = 0; turn < 20000; ++turn)
                {
                    const bool isRight = pick(0, 1) == 1;
                    bool& first = isRight ? contacts.encoderA : contacts.encoderB;
                    bool& second = isRight ? contacts.encoderB : contacts.encoderA;
                    move(first, true);
                    move(second, true);
                    move(first, false);
                    move(second, false);
                    const PanelEvents events = input.Take();
                    REQUIRE(events.clicksRight == (isRight ? 1U : 0U));
                    REQUIRE(events.clicksLeft == (isRight ? 0U : 1U));
                }
            }
        }

        TEST_CASE("A press needs 20 ms, and starts again after each bounce")
        {
            Hands hands;
            hands.contacts.start = true;
            hands.Wait(19ms);
            CHECK_FALSE(hands.input.Take().isStartPressed);
            hands.Wait(1ms);
            CHECK(hands.input.Take().isStartPressed);

            hands.contacts.start = false;
            hands.Wait(19ms);
            hands.contacts.start = true; // It never counted as let go
            hands.Wait(1ms);
            hands.contacts.start = false;
            hands.Wait(19ms);
            hands.contacts.start = true;
            hands.Wait(100ms);
            CHECK_FALSE(hands.input.Take().isStartPressed);

            hands.contacts.start = false;
            hands.Wait(20ms);
            hands.contacts.start = true;
            hands.Wait(19ms);
            CHECK_FALSE(hands.input.Take().isStartPressed);
            hands.Wait(1ms);
            CHECK(hands.input.Take().isStartPressed);
        }

        TEST_CASE("A button is stuck after exactly 3 seconds")
        {
            PanelInput input;
            PanelContacts contacts;
            contacts.stop = true;
            for (int i = 0; i < 2999; ++i)
            {
                input.Sample(contacts, 1ms);
            }
            CHECK(input.GetStuckButton() == Control::StuckButton::None);
            input.Sample(contacts, 1ms);
            CHECK(input.GetStuckButton() == Control::StuckButton::Stop);
        }

        TEST_CASE("Each way of moving the knob, one quarter at a time")
        {
            // The contacts of A and B as bits, from the first sample on, and the clicks to the right less those to the left
            struct Row
            {
                const char* name;
                std::vector<unsigned> positions;
                int clicks;
            };
            const std::vector<Row> rows{
                {"right", {0, 1, 3, 2, 0}, 1},
                {"left", {0, 2, 3, 1, 0}, -1},
                {"half way right, then back", {0, 1, 3, 1, 0}, 0},
                {"half way left, then back", {0, 2, 3, 2, 0}, 0},
                {"three quarters right, then back", {0, 1, 3, 2, 3, 1, 0}, 0},
                {"right with bounce at each step", {0, 1, 0, 1, 3, 1, 3, 2, 3, 2, 0, 2, 0}, 1},
                {"right with the first step missed", {0, 3, 2, 0}, 1},
                {"left with the first step missed", {0, 3, 1, 0}, -1},
                {"only one step seen each way", {0, 3, 0}, 0},
                {"twice right", {0, 1, 3, 2, 0, 1, 3, 2, 0}, 2},
                {"right, then left", {0, 1, 3, 2, 0, 2, 3, 1, 0}, 0},
                {"a quarter each time never adds up", {0, 1, 3, 0, 1, 3, 0}, 2}, // The missed step was most likely the same way
                {"at rest between clicks at startup", {3, 2, 0}, 1},
                {"nearly at rest at startup", {2, 0}, 0},
                {"nearly at rest at startup, the other way", {1, 0}, 0},
            };
            for (const Row& row : rows)
            {
                CAPTURE(row.name);
                PanelInput input;
                std::uint32_t right = 0U;
                std::uint32_t left = 0U;
                for (const unsigned position : row.positions)
                {
                    PanelContacts contacts;
                    contacts.encoderA = (position & 1U) != 0U;
                    contacts.encoderB = (position & 2U) != 0U;
                    input.Sample(contacts, 1ms);
                    const PanelEvents events = input.Take();
                    right += events.clicksRight;
                    left += events.clicksLeft;
                }
                CHECK(static_cast<int>(right) - static_cast<int>(left) == row.clicks);
                CHECK(right + left == (std::string(row.name) == "right, then left" ? 2U : static_cast<unsigned>(std::abs(row.clicks))));
            }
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
