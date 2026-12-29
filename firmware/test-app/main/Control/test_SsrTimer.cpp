#include <doctest/doctest.h>
#include "Control/SsrTimer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace HeatTreatFurnace::Test
{
    using namespace Control;
    using namespace std::chrono_literals;

    namespace
    {
        /// Runs the timer as a driver would, with a control loop that renews its command every 100 ms
        struct TimerFixture
        {
            struct Pulse
            {
                Micros start;
                Micros length;
            };

            SsrTimer timer;
            SsrCommand command;
            Micros now{1'000'000};
            std::vector<Pulse> pulses;
            std::vector<Micros> onChecks;
            std::vector<Micros> offChecks;
            bool isOn = false;
            bool isLoopRunning = true;
            bool hasStalled = false;

            TimerFixture(SsrMode aMode, float aPercent, Millis aWindow, int aMainsHz = 60)
            {
                command.mode = aMode;
                command.power = static_cast<std::int32_t>(std::lround(aPercent * 100.0F));
                command.window = aWindow;
                command.mainsCycle = Micros{std::lround(1.0e6 / aMainsHz)};
                Send();
            }

            void Send()
            {
                timer.Set(command, now);
                PrivUpdate();
            }

            void Run(Micros aTime)
            {
                const Micros end = now + aTime;
                while (now < end)
                {
                    now = std::min({end, nextTimer, nextLoop});
                    if (now >= nextTimer)
                    {
                        PrivUpdate();
                    }
                    if (now >= nextLoop)
                    {
                        nextLoop = now + 100ms;
                        if (isLoopRunning)
                        {
                            Send();
                        }
                    }
                }
            }

            [[nodiscard]] double GetPercentOn(Micros aTime)
            {
                const Micros before = timer.GetStatus().onTime;
                Run(aTime);
                PrivUpdate();
                return 100.0 * std::chrono::duration<double>(timer.GetStatus().onTime - before) / std::chrono::duration<double>(aTime);
            }

        private:
            void PrivUpdate()
            {
                const SsrTimer::Step step = timer.Update(now);
                hasStalled = hasStalled || step.next <= now;
                if (step.isMeasurementDue)
                {
                    (step.isMeasurementOn ? onChecks : offChecks).push_back(now);
                }
                if (step.isOn && !isOn)
                {
                    pulses.push_back({now, 0us});
                }
                if (!step.isOn && isOn)
                {
                    pulses.back().length = now - pulses.back().start;
                }
                isOn = step.isOn;
                nextTimer = step.next;
            }

            Micros nextTimer{0};
            Micros nextLoop{1'000'000};
        };

        Micros LongestGap(const std::vector<Micros>& someTimes)
        {
            Micros longest{0};
            for (std::size_t i = 1; i < someTimes.size(); ++i)
            {
                longest = std::max(longest, someTimes[i] - someTimes[i - 1]);
            }
            return longest;
        }
    }

    TEST_SUITE("SSR timer")
    {
        TEST_CASE("The average power is right at every percentage and window")
        {
            for (const Millis window : {1ms, 50ms, 100ms, 500ms, 1000ms, 2000ms, 5000ms, 60000ms})
            {
                for (const int mains : {50, 60})
                {
                    for (int percent = 0; percent <= 100; ++percent)
                    {
                        CAPTURE(window.count());
                        CAPTURE(mains);
                        CAPTURE(percent);
                        TimerFixture fixture(SsrMode::Regulate, static_cast<float>(percent), window, mains);
                        // Whole windows, and long enough for a few cycles of rounding not to matter
                        const Micros time = std::max<Micros>(5min, window * 20);
                        CHECK(fixture.GetPercentOn(time) == doctest::Approx(percent).epsilon(0.0005).scale(100.0));
                        CHECK_FALSE(fixture.hasStalled);
                    }
                }
            }
        }

        TEST_CASE("Every pulse and gap is a whole number of mains cycles")
        {
            for (const int mains : {50, 60})
            {
                for (const float percent : {1.0F, 33.0F, 50.0F, 72.0F, 99.0F})
                {
                    TimerFixture fixture(SsrMode::Regulate, percent, 100ms, mains);
                    fixture.Run(60s);
                    REQUIRE(fixture.pulses.size() > 2U);
                    fixture.pulses.pop_back(); // May not have finished
                    for (std::size_t i = 0; i < fixture.pulses.size(); ++i)
                    {
                        const TimerFixture::Pulse& pulse = fixture.pulses[i];
                        CHECK((pulse.length % fixture.command.mainsCycle).count() == 0);
                        CHECK(((pulse.start - fixture.pulses.front().start) % fixture.command.mainsCycle).count() == 0);
                    }
                }
            }
        }

        TEST_CASE("Both checks happen at least every 5 s, even when every pulse is short")
        {
            for (const float percent : {10.0F, 50.0F, 90.0F})
            {
                for (const Millis window : {50ms, 100ms, 1000ms, 2000ms})
                {
                    CAPTURE(percent);
                    CAPTURE(window.count());
                    TimerFixture fixture(SsrMode::Regulate, percent, window);
                    fixture.Run(5min);
                    CHECK(fixture.onChecks.size() >= 55U);
                    CHECK(fixture.offChecks.size() >= 55U);
                    CHECK(LongestGap(fixture.onChecks) <= 5s + window + 200ms);
                    CHECK(LongestGap(fixture.offChecks) <= 5s + window + 200ms);
                }
            }
        }

        TEST_CASE("Only pulses long enough to measure are measured")
        {
            TimerFixture fixture(SsrMode::Regulate, 50.0F, 100ms);
            fixture.Run(4s);
            CHECK(fixture.onChecks.empty()); // 50 ms at 60 Hz, and a check needs 53.3
            fixture.Run(2s);
            CHECK(fixture.onChecks.size() == 1U);

            TimerFixture longer(SsrMode::Regulate, 70.0F, 100ms);
            longer.Run(1s);
            CHECK(longer.onChecks.size() >= 5U);
        }

        TEST_CASE("There are no checks to force at 0% and 100%")
        {
            TimerFixture none(SsrMode::Regulate, 0.0F, 100ms);
            none.Run(1min);
            CHECK(none.pulses.empty());
            CHECK(none.offChecks.size() >= 59U);

            TimerFixture full(SsrMode::Regulate, 100.0F, 100ms);
            full.Run(1min);
            CHECK(full.pulses.size() == 1U);
            CHECK(full.isOn);
            CHECK(full.onChecks.size() >= 59U);
        }

        TEST_CASE("A new power waits for the next window")
        {
            TimerFixture fixture(SsrMode::Regulate, 50.0F, 10s);
            fixture.Run(1s);
            fixture.command.power = 0;
            fixture.Run(3500ms);
            CHECK(fixture.isOn);
            fixture.Run(30s);
            CHECK(fixture.pulses.size() == 1U);
            CHECK(fixture.pulses.front().length.count() == doctest::Approx(5.0e6).epsilon(0.01));
        }

        TEST_CASE("Power that comes and goes doesn't switch the SSR more than once a window")
        {
            TimerFixture fixture(SsrMode::Regulate, 2.0F, 5s);
            for (int i = 0; i < 2000; ++i)
            {
                fixture.command.power = (i % 2) == 0 ? 200 : 0;
                fixture.Run(100ms);
            }
            CHECK(fixture.pulses.size() <= 41U);
        }

        TEST_CASE("Off is immediate, even in the middle of a pulse")
        {
            TimerFixture fixture(SsrMode::Regulate, 50.0F, 60s);
            fixture.Run(1s);
            REQUIRE(fixture.isOn);
            fixture.command.mode = SsrMode::Off;
            fixture.Send();
            CHECK_FALSE(fixture.isOn);
            fixture.Run(1min);
            CHECK(fixture.pulses.size() == 1U);
        }

        TEST_CASE("Without permission it switches off within a second, and stays off until the next command")
        {
            for (const SsrMode mode : {SsrMode::On, SsrMode::Regulate})
            {
                for (const Millis window : {100ms, 60000ms})
                {
                    TimerFixture fixture(mode, 90.0F, window);
                    fixture.Run(2s);
                    fixture.isLoopRunning = false;
                    const Micros stopped = fixture.now;
                    fixture.Run(5s);
                    REQUIRE_FALSE(fixture.isOn);
                    const TimerFixture::Pulse last = fixture.pulses.back();
                    CHECK(last.start + last.length <= stopped + 1010ms);
                    const std::size_t pulses = fixture.pulses.size();
                    fixture.Run(10min);
                    CHECK(fixture.pulses.size() == pulses);

                    fixture.isLoopRunning = true;
                    fixture.Run(1s);
                    CHECK(fixture.pulses.size() > pulses);
                }
            }
        }

        TEST_CASE("The status adds up finished windows")
        {
            TimerFixture fixture(SsrMode::Regulate, 30.0F, 5s);
            fixture.Run(10500ms);
            const SsrStatus& status = fixture.timer.GetStatus();
            CHECK(status.windows == 2U);
            CHECK(status.windowsTime.count() == doctest::Approx(10.0e6).epsilon(0.001));
            CHECK(status.windowsOnTime.count() == doctest::Approx(3.0e6).epsilon(0.001));
            CHECK(status.onTime > status.windowsOnTime);
            CHECK(status.switches == 5U); // On at 0, 5 and 10 s, and off between them
        }

        TEST_CASE("A measurement is due exactly when the current has been steady for 2 cycles")
        {
            TimerFixture fixture(SsrMode::On, 0.0F, 100ms, 50);
            const Micros start = fixture.now;
            fixture.Run(2s);
            REQUIRE_FALSE(fixture.onChecks.empty());
            CHECK(fixture.onChecks.front() - start == Micros{60'000});
        }

        TEST_CASE("A forced check is no longer than it has to be")
        {
            TimerFixture fixture(SsrMode::Regulate, 1.0F, 100ms, 50);
            fixture.Run(6s);
            Micros longest{0};
            for (const TimerFixture::Pulse& pulse : fixture.pulses)
            {
                longest = std::max(longest, pulse.length);
            }
            CHECK(longest == Micros{60'000});
        }

        TEST_CASE("Windows are rounded to the nearest whole cycle, and are at least one")
        {
            struct Case
            {
                Millis window;
                Micros expected;
            };
            for (const Case& item : {Case{100ms, 100ms}, Case{110ms, 120ms}, Case{109ms, 100ms}, Case{1ms, 20ms}})
            {
                TimerFixture fixture(SsrMode::Regulate, 50.0F, item.window, 50);
                fixture.Run(2s);
                const SsrStatus status = fixture.timer.GetStatus();
                CHECK(status.windowsTime / status.windows == item.expected);
            }
        }

        TEST_CASE("Regulating again after a stop starts a new window")
        {
            TimerFixture fixture(SsrMode::Regulate, 50.0F, 60s);
            fixture.Run(1s);
            fixture.command.mode = SsrMode::Off;
            fixture.Send();
            fixture.Run(1s);
            fixture.command.mode = SsrMode::Regulate;
            fixture.command.power = 1000;
            fixture.Send();
            fixture.Run(20s);
            CHECK(fixture.pulses.back().length > 5900ms);
            CHECK(fixture.pulses.back().length < 6100ms);
        }

        TEST_CASE("Heat saved up before a stop or 0% isn't given afterwards")
        {
            for (const bool isStop : {true, false})
            {
                // 10% of 100 ms is less than a cycle, so the first window is always off
                TimerFixture fixture(SsrMode::Regulate, 10.0F, 100ms, 50);
                fixture.Run(50ms);
                REQUIRE(fixture.pulses.empty());
                const SsrCommand before = fixture.command;
                fixture.command.mode = isStop ? SsrMode::Off : SsrMode::Regulate;
                fixture.command.power = 0;
                fixture.Send();
                fixture.Run(500ms);
                fixture.command = before;
                fixture.Send();
                const Micros start = fixture.now;
                fixture.Run(1s);
                REQUIRE_FALSE(fixture.pulses.empty());
                CHECK(fixture.pulses.front().start - start >= 100ms);
            }
        }

        TEST_CASE("Heat given in advance for a check is still owed after 0%")
        {
            TimerFixture fixture(SsrMode::Regulate, 1.0F, 100ms, 50);
            while (fixture.pulses.empty() || fixture.pulses.back().length < 60ms)
            {
                REQUIRE(fixture.now < 10s);
                fixture.Run(10ms);
            }
            const std::size_t count = fixture.pulses.size();
            fixture.command.power = 0;
            fixture.Run(300ms);
            fixture.command.power = 1000;
            const Micros start = fixture.now;
            fixture.Run(3s);
            REQUIRE(fixture.pulses.size() > count);
            CHECK(fixture.pulses[count].start - start > 400ms);
        }

        TEST_CASE("Forced checks wait 5 s after regulating begins")
        {
            for (const bool isMostlyOn : {true, false})
            {
                TimerFixture fixture(isMostlyOn ? SsrMode::On : SsrMode::Off, isMostlyOn ? 99.0F : 1.0F, 100ms, 50);
                fixture.Run(10s);
                fixture.command.mode = SsrMode::Regulate;
                fixture.Send();
                fixture.onChecks.clear();
                fixture.offChecks.clear();
                fixture.Run(4s);
                CHECK((isMostlyOn ? fixture.offChecks : fixture.onChecks).empty());
                fixture.Run(2s);
                CHECK_FALSE((isMostlyOn ? fixture.offChecks : fixture.onChecks).empty());
            }
        }
    }
}
