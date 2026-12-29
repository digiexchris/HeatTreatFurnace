#include <doctest/doctest.h>
#include "FakeFurnace.hpp"

#include <atomic>
#include <cmath>
#include <random>
#include <thread>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;

    TEST_SUITE("Control loop")
    {
        TEST_CASE("Progress covers the whole profile, and survives a stop")
        {
            ControlFixture fixture;
            REQUIRE(fixture.Load(ControlFixture::TwoSegments()) == Result::Accepted);
            CHECK(fixture.Get().profileElapsed == Millis{0});
            CHECK(fixture.Get().profileLength == std::chrono::minutes(30));

            // Minute 17 is 2 minutes into the second segment, which starts at minute 15
            REQUIRE(fixture.Jump(17min) == Result::Accepted);
            CHECK(fixture.Get().placeSegment == 2U);
            CHECK(fixture.Get().segment == 0U);
            REQUIRE(fixture.Start() == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ProfileRunning, std::chrono::seconds(10)));
            const Snapshot snapshot = fixture.Get();
            CHECK(snapshot.segment == 2U);
            CHECK(snapshot.profileElapsed == std::chrono::minutes(15) + snapshot.segmentElapsed);
            CHECK(snapshot.profileElapsed >= std::chrono::minutes(17));

            REQUIRE(fixture.Send(CommandId::Stop) == Result::Accepted);
            CHECK(fixture.Get().profileElapsed >= snapshot.profileElapsed);
        }

        TEST_CASE("A profile runs from load to completed, with a stop and resume")
        {
            ControlFixture fixture;
            REQUIRE(fixture.Load(ControlFixture::TwoSegments()) == Result::Accepted);
            REQUIRE(fixture.Start() == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
            CHECK(fixture.Get().targetTemp == doctest::Approx(20.0F).epsilon(0.05));

            fixture.Run(400s);
            REQUIRE(fixture.Send(CommandId::Stop) == Result::Accepted);
            fixture.Run(1s);
            const Millis place = fixture.Get().segmentElapsed;
            CHECK(place > 300s);
            CHECK_FALSE(fixture.furnace.ssr);
            CHECK_FALSE(fixture.furnace.k1);

            REQUIRE(fixture.Start() == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
            CHECK(fixture.Get().segmentElapsed >= place);
            CHECK(fixture.Get().segmentElapsed < place + 5s);

            REQUIRE(fixture.RunUntil(State::ProfileCompleted, 4h));
            fixture.Run(1s);
            CHECK(fixture.furnace.readings.kilnTemp == doctest::Approx(150.0F).epsilon(0.05));
            CHECK_FALSE(fixture.furnace.ssr);
            CHECK_FALSE(fixture.furnace.k1);
            CHECK_FALSE(fixture.Get().hasTarget);
            CHECK_FALSE(fixture.furnace.k1MovedUnderLoad);
        }

        TEST_CASE("A stopped profile keeps its place through a manual hold")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.Run(300s);
            fixture.Send(CommandId::SelectManual);
            const Millis place = fixture.Get().segmentElapsed;
            CHECK(fixture.SetTemp(60.0F) == Result::Accepted);
            fixture.Run(60s);
            CHECK(fixture.Get().state == State::ManualHolding);
            fixture.Send(CommandId::Off);
            fixture.Send(CommandId::SelectProfile);
            CHECK(fixture.Get().state == State::ProfileStopped);
            CHECK(fixture.Get().segmentElapsed == place);
        }

        TEST_CASE("Manual holds its target until stopped")
        {
            ControlFixture fixture;
            fixture.Send(CommandId::SelectManual);
            REQUIRE(fixture.SetTemp(200.0F) == Result::Accepted);
            fixture.Run(2h);
            CHECK(fixture.Get().state == State::ManualHolding);
            CHECK(fixture.furnace.readings.kilnTemp == doctest::Approx(200.0F).epsilon(0.03));

            CHECK(fixture.SetTemp(180.0F) == Result::Accepted);
            CHECK(fixture.furnace.k1Closures == 1);
            fixture.Send(CommandId::Stop);
            CHECK_FALSE(fixture.furnace.ssr);
        }

        TEST_CASE("A refused command doesn't disturb a run")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            CHECK(fixture.Load(ControlFixture::TwoSegments()) == Result::NotAllowedNow);
            CHECK(fixture.Start() == Result::NotAllowedNow);
            CHECK(fixture.SetTemp(100.0F) == Result::NotAllowedNow);
            CHECK(fixture.Send(CommandId::SelectProfile) == Result::Accepted);
            CHECK(fixture.Get().state == State::ProfileRunning);
        }

        TEST_CASE("The profile clock waits while the kiln is outside the band")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::MakeProfile({{200.0F, 0, 60}}));
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.Run(120s);
            CHECK(fixture.Get().segmentElapsed == Millis{0});
            CHECK(fixture.Get().isWaitingForTemperature);
        }

        TEST_CASE("The wait is separate from the PID's band, and a profile can have its own")
        {
            struct Case
            {
                float preference;
                std::optional<float> own;
                float kiln;
                bool isWaiting;
            };
            // The target is 200, the PID's band is 25, and leaving takes 2 more
            for (const Case& item : {Case{25.0F, std::nullopt, 176.0F, false}, Case{25.0F, std::nullopt, 174.0F, true},
                                     Case{10.0F, std::nullopt, 189.0F, true}, Case{10.0F, std::nullopt, 191.0F, false},
                                     Case{25.0F, 10.0F, 189.0F, true}, Case{10.0F, 40.0F, 161.0F, false}, Case{10.0F, 40.0F, 241.0F, true},
                                     Case{0.0F, std::nullopt, 20.0F, false}, Case{25.0F, 0.0F, 20.0F, false}, Case{0.0F, 25.0F, 20.0F, true}})
            {
                CAPTURE(item.preference);
                CAPTURE(item.kiln);
                ControlConfig config;
                config.profileWait = item.preference;
                ControlFixture fixture(config);
                fixture.furnace.heatRate = 0.0F;
                fixture.furnace.readings.kilnTemp = item.kiln;
                Furnace::Profile profile = ControlFixture::MakeProfile({{200.0F, 0, 60}});
                profile.waitWithin = item.own;
                fixture.Load(profile);
                fixture.Start();
                REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
                fixture.Run(30s);
                CHECK(fixture.Get().isWaitingForTemperature == item.isWaiting);
                CHECK((fixture.Get().segmentElapsed == Millis{0}) == item.isWaiting);
            }
        }

        TEST_CASE("Once caught up, falling behind takes 2 degrees more than the wait")
        {
            ControlFixture fixture;
            fixture.furnace.heatRate = 0.0F;
            fixture.furnace.readings.kilnTemp = 176.0F;
            fixture.Load(ControlFixture::MakeProfile({{200.0F, 0, 600}}));
            fixture.Start();
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
            fixture.Run(1s);
            for (const auto& item : {std::pair{174.0F, false}, {172.0F, true}, {174.0F, true}, {176.0F, false}})
            {
                CAPTURE(item.first);
                fixture.furnace.readings.kilnTemp = item.first;
                fixture.Run(200ms);
                CHECK(fixture.Get().isWaitingForTemperature == item.second);
            }
        }

        TEST_CASE("A place part way into a ramp gives the target the profile planned, whatever the furnace's temperature")
        {
            Furnace::Profile profile = ControlFixture::TwoSegments();
            profile.startTemp = 40.0F;
            for (const float kiln : {20.0F, 90.0F, 300.0F})
            {
                CAPTURE(kiln);
                ControlFixture fixture;
                fixture.furnace.readings.kilnTemp = kiln;
                fixture.Load(profile);
                CHECK(fixture.Jump(30min) == Result::InvalidPosition);
                CHECK(fixture.Jump(5min) == Result::Accepted);
                CHECK(fixture.Get().state == State::ProfileReady);
                CHECK_FALSE(fixture.furnace.k1);
                fixture.Start();
                REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
                CHECK(fixture.Get().targetTemp == doctest::Approx(70.0F).epsilon(0.01));
            }
        }

        TEST_CASE("Starting at the beginning goes to the start temperature first")
        {
            ControlFixture fixture;
            fixture.furnace.readings.kilnTemp = 100.0F;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.Run(5min);
            CHECK(fixture.Get().targetTemp == doctest::Approx(20.0F));
            CHECK(fixture.Get().power == doctest::Approx(0.0F));
            CHECK(fixture.Get().profileElapsed == Millis{0});
            CHECK(fixture.Get().isWaitingForTemperature);
        }

        TEST_CASE("A jump during a run goes there at once, in the same run, without testing the power again")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.Run(60s);
            const Snapshot before = fixture.Get();
            for (const auto& item : {std::pair{std::chrono::seconds(12min), 100.0F}, {std::chrono::seconds(20min), 125.0F}, {std::chrono::seconds(28min), 150.0F}, {0s, 20.0F}})
            {
                const auto& time = item.first;
                const auto& target = item.second;
                CAPTURE(time.count());
                CHECK(fixture.Jump(time) == Result::Accepted);
                CHECK(fixture.Get().state == State::ProfileRunning);
                CHECK(fixture.Get().targetTemp == doctest::Approx(target).epsilon(0.01));
            }
            CHECK(fixture.Get().runNumber == before.runNumber);
            CHECK(fixture.Get().place.charge >= before.place.charge);
            CHECK(fixture.furnace.k1Closures == 1);
            CHECK(fixture.Get().fault == FaultCode::None);
        }

        TEST_CASE("Moving a stopped run keeps the same run, unless it's moved back to near the beginning")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments()); // 30 minutes long, so the beginning is the first 6
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.Run(59900ms);
            if (fixture.Get().place.elapsed % 1000 == Millis{0})
            {
                fixture.Run(ControlFixture::CYCLE);
            }
            fixture.Send(CommandId::Stop);
            const RunPlace place = fixture.Get().place;
            CHECK(place.elapsed % 1000 != Millis{0}); // The page only knows whole seconds
            fixture.Jump(20min);
            CHECK(fixture.Get().place.isMoved);
            fixture.Jump(std::chrono::duration_cast<std::chrono::seconds>(place.elapsed));
            CHECK_FALSE(fixture.Get().place.isMoved);
            CHECK(fixture.Get().place.elapsed == place.elapsed);
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            CHECK(fixture.Get().runNumber == 1U); // Where it stopped, though that's near the beginning

            for (const auto& item : {std::pair{std::chrono::seconds(20min), 1U}, {361s, 1U}, {360s, 2U}, {0s, 3U}})
            {
                const auto& time = item.first;
                const auto& run = item.second;
                CAPTURE(time.count());
                const RunPlace before = fixture.Get().place;
                fixture.Send(CommandId::Stop);
                fixture.Jump(time);
                fixture.Start();
                fixture.RunUntil(State::ProfileRunning, 5s);
                CHECK(fixture.Get().runNumber == run);
                CHECK((fixture.Get().place.runTime >= before.runTime) == (run == 1U));
                CHECK(((run != 1U) || (fixture.Get().place.charge >= before.charge)));
                fixture.Run(2min);
            }

            // Not a restart, because it never stopped
            fixture.Jump(0s);
            CHECK(fixture.Get().runNumber == 3U);
        }

        TEST_CASE("Run time is real time since the first start, and counts waiting, pauses, and stops it carried on from")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.Run(5min);
            CHECK(fixture.Get().place.runTime >= Millis(5min));
            CHECK(fixture.Get().place.runTime <= Millis(5min) + 5s);
            CHECK(fixture.Get().place.waitTime == Millis{0});

            fixture.Jump(20min); // Too hot to reach at once, so the clock waits
            fixture.Run(1min);
            const RunPlace waiting = fixture.Get().place;
            CHECK(waiting.waitTime >= 50s);
            CHECK(waiting.waitTime <= 61s);

            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(5min);
            CHECK(fixture.Get().place.runTime == waiting.runTime + 5min);
            CHECK(fixture.Get().place.waitTime == waiting.waitTime);
            fixture.furnace.readings.isLidClosed = true;
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 10s));

            fixture.Send(CommandId::Stop);
            const RunPlace stopped = fixture.Get().place;
            fixture.Run(20min);
            CHECK(fixture.Get().place.runTime - stopped.runTime <= 100ms);
            CHECK(fixture.Get().place.stoppedTime >= Millis(20min));
            fixture.Start();
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 10s));
            CHECK(fixture.Get().place.runTime >= stopped.runTime + 20min);
            CHECK(fixture.Get().place.stoppedTime == Millis{0});
            CHECK(fixture.Get().runNumber == 1U);
        }

        TEST_CASE("A run stopped for an hour is over, even in Manual, but keeps its place")
        {
            for (const bool isManual : {false, true})
            {
                CAPTURE(isManual);
                ControlFixture fixture;
                fixture.Load(ControlFixture::TwoSegments());
                fixture.Start();
                fixture.RunUntil(State::ProfileRunning, 5s);
                fixture.Run(5min);
                fixture.Send(CommandId::Stop);
                const RunPlace before = fixture.Get().place;
                if (isManual)
                {
                    fixture.Send(CommandId::SelectManual);
                    fixture.SetTemp(60.0F);
                }
                fixture.Run(59min);
                CHECK_FALSE(fixture.Get().place.isEnded);
                fixture.Run(2min);
                CHECK(fixture.Get().place.isEnded);
                CHECK(fixture.Get().place.elapsed == before.elapsed);
                CHECK(fixture.Get().place.charge == doctest::Approx(before.charge));
                fixture.Send(CommandId::SelectProfile);
                CHECK(fixture.Get().state == State::ProfileStopped);
                fixture.Start();
                REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
                CHECK(fixture.Get().runNumber == 2U);
                CHECK(fixture.Get().profileElapsed >= before.elapsed);
                CHECK(fixture.Get().place.runTime < 1s);
                CHECK(fixture.Get().place.charge < before.charge);
                CHECK_FALSE(fixture.Get().place.isEnded);
            }
        }

        TEST_CASE("Time held runs from Hold Temperature until it stops, through a pause, and starts again with the next hold")
        {
            ControlFixture fixture;
            fixture.Send(CommandId::SelectManual);
            fixture.SetTemp(100.0F);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            fixture.Run(2min);
            fixture.SetTemp(120.0F);
            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(3min);
            fixture.furnace.readings.isLidClosed = true;
            REQUIRE(fixture.RunUntil(State::ManualHolding, 10s));
            CHECK(fixture.Get().holdTime >= Millis(5min));
            CHECK(fixture.Get().holdTime <= Millis(5min) + 10s);
            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(1s);
            fixture.Send(CommandId::Stop);
            const Millis held = fixture.Get().holdTime;
            const double used = fixture.Get().holdCharge;
            CHECK(used > 0.0);
            fixture.furnace.readings.isLidClosed = true;
            fixture.Run(5min);
            CHECK(fixture.Get().holdTime == held);
            fixture.SetTemp(100.0F);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            CHECK(fixture.Get().holdTime < 1s);
            CHECK(fixture.Get().holdCharge < used / 10.0);
        }

        TEST_CASE("A completed profile starts again from the beginning, or from a chosen place")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::MakeProfile({{20.0F, 0, 10}, {25.0F, 0, 10}}));
            fixture.Start();
            REQUIRE(fixture.RunUntil(State::ProfileCompleted, 1min));
            CHECK(fixture.Get().profileElapsed == 20s);
            CHECK(fixture.Get().place.elapsed == Millis{0});
            fixture.Jump(12s);
            CHECK(fixture.Get().state == State::ProfileReady);
            CHECK(fixture.Get().placeSegment == 2U);
            fixture.Start();
            REQUIRE(fixture.RunUntil(State::ProfileCompleted, 1min));
            fixture.Start();
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
            CHECK(fixture.Get().segment == 1U);
            CHECK(fixture.Get().runNumber == 3U);
        }

        TEST_CASE("An open lid stops the heat at once, and closing it carries on from the same place")
        {
            for (const bool isManual : {false, true})
            {
                CAPTURE(isManual);
                ControlFixture fixture;
                if (isManual)
                {
                    fixture.Send(CommandId::SelectManual);
                    fixture.SetTemp(300.0F);
                }
                else
                {
                    fixture.Load(ControlFixture::TwoSegments());
                    fixture.Start();
                }
                const State heating = isManual ? State::ManualHolding : State::ProfileRunning;
                const State paused = isManual ? State::ManualPaused : State::ProfilePaused;
                REQUIRE(fixture.RunUntil(heating, 5s));
                fixture.Run(2min);
                const Snapshot before = fixture.Get();

                fixture.furnace.readings.isLidClosed = false;
                fixture.loop.Cycle(ControlFixture::CYCLE);
                CHECK_FALSE(fixture.furnace.ssr);
                CHECK(fixture.Get().state == paused);
                fixture.Run(ControlFixture::CYCLE); // K1 opens once the SSR has been off for a cycle
                CHECK_FALSE(fixture.furnace.k1);
                fixture.Run(14min);
                CHECK(fixture.Get().state == paused);
                CHECK(fixture.Get().fault == FaultCode::None);
                CHECK(fixture.furnace.readings.isK2Closed);
                CHECK(fixture.Get().profileElapsed == before.profileElapsed);
                CHECK(fixture.Get().pauseTimeLeft <= 60s);
                CHECK(fixture.Get().pauseTimeLeft >= 59s);

                fixture.furnace.readings.isLidClosed = true;
                fixture.Run(1900ms);
                CHECK(fixture.Get().state == paused);
                REQUIRE(fixture.RunUntil(heating, 5s));
                CHECK(fixture.Get().runNumber == before.runNumber);
                CHECK(fixture.Get().holdNumber == before.holdNumber);
                CHECK(fixture.Get().holdCharge >= before.holdCharge);
                CHECK(fixture.Get().place.charge >= before.place.charge);
                CHECK_FALSE(fixture.Get().hasLidTimedOut);
            }
        }

        TEST_CASE("A lid left open too long needs Start again, even if the switch chatters")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            for (int i = 0; i < 15 * 60; ++i)
            {
                fixture.furnace.readings.isLidClosed = (i % 2) == 1;
                fixture.Run(1s);
            }
            CHECK(fixture.Get().state == State::ProfileStopped);
            CHECK(fixture.Get().hasLidTimedOut);
            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(1s);
            CHECK(fixture.Start() == Result::LidOpen);
            fixture.furnace.readings.isLidClosed = true;
            fixture.Run(1min);
            CHECK(fixture.Get().state == State::ProfileStopped);
            CHECK_FALSE(fixture.furnace.k1);
            CHECK(fixture.Start() == Result::Accepted);
            CHECK_FALSE(fixture.Get().hasLidTimedOut);
        }

        TEST_CASE("Opening the lid during the power check cancels it, and it starts again when the lid closes")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.Run(300ms);
            REQUIRE(fixture.Get().state == State::ProfileChecking);
            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(1s);
            CHECK(fixture.Get().state == State::ProfilePaused);
            CHECK(fixture.Get().selfTestStep == PowerSelfTest::Step::Idle);
            fixture.furnace.readings.isLidClosed = true;
            CHECK(fixture.RunUntil(State::ProfileRunning, 10s));

            fixture.Send(CommandId::Stop);
            fixture.Send(CommandId::Clear);
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(1s);
            fixture.Send(CommandId::Stop);
            CHECK(fixture.Get().state == State::ProfileReady);
        }

        TEST_CASE("Stop, switching off, and a fault end a pause for good")
        {
            for (int way = 0; way < 4; ++way)
            {
                CAPTURE(way);
                ControlFixture fixture;
                fixture.Load(ControlFixture::TwoSegments());
                fixture.Start();
                fixture.RunUntil(State::ProfileRunning, 5s);
                fixture.furnace.readings.isLidClosed = false;
                fixture.Run(1s);
                CHECK(fixture.Jump(20min) == Result::Accepted);
                CHECK(fixture.Get().state == State::ProfilePaused);
                CHECK(fixture.Get().segment == 2U);
                if (way == 0) { fixture.Send(CommandId::Stop); }
                if (way == 1) { fixture.Send(CommandId::Off); }
                if (way == 2) { fixture.furnace.readings.isK2Closed = false; }
                if (way == 3) { fixture.furnace.readings.caseTemp = 90.0F; }
                fixture.Run(1s);
                const State expected[] = {State::ProfileStopped, State::Off, State::ProfileStopped, State::Fault};
                CHECK(fixture.Get().state == expected[way]);
                fixture.furnace.readings.isLidClosed = true;
                fixture.Run(1min);
                CHECK(fixture.Get().state == expected[way]);
                CHECK_FALSE(fixture.furnace.k1);
            }
        }

        TEST_CASE("Without a lid switch, the reading is ignored")
        {
            ControlConfig config;
            config.isLidSwitchFitted = false;
            ControlFixture fixture(config);
            fixture.Load(ControlFixture::TwoSegments());
            fixture.furnace.isLidSwitchFitted = false;
            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(ControlFixture::CYCLE);
            CHECK(fixture.Get().isLidClosed);
            CHECK_FALSE(fixture.Get().isLidSwitchFitted);
            CHECK(fixture.Start() == Result::Accepted);
            CHECK(fixture.RunUntil(State::ProfileRunning, 5s));
            fixture.Run(20min);
            CHECK(fixture.Get().state == State::ProfileRunning);
            CHECK_FALSE(fixture.Get().hasLidTimedOut);
        }

        TEST_CASE("Switching off at the furnace stops the run without a fault")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.furnace.readings.isK2Closed = false;
            fixture.Run(1s);
            CHECK(fixture.Get().state == State::ProfileStopped);
            CHECK(fixture.Get().fault == FaultCode::None);
            CHECK_FALSE(fixture.furnace.ssr);
        }

        TEST_CASE("A fault opens everything in the same cycle and stays until cleared")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            fixture.Start();
            fixture.RunUntil(State::ProfileRunning, 5s);
            fixture.Run(60s);
            fixture.furnace.readings.caseTemp = 200.0F;
            fixture.Run(ControlFixture::CYCLE);
            CHECK(fixture.Get().state == State::Fault);
            CHECK(fixture.Get().fault == FaultCode::CaseTooHot);
            CHECK_FALSE(fixture.furnace.ssr);
            CHECK_FALSE(fixture.furnace.k1);
            CHECK_FALSE(fixture.furnace.k2Hold);

            CHECK(fixture.Send(CommandId::ClearFault) == Result::FaultCausePresent);
            fixture.furnace.readings.caseTemp = 20.0F;
            fixture.Run(10s);
            CHECK(fixture.Get().state == State::Fault);
            CHECK(fixture.Send(CommandId::ClearFault) == Result::Accepted);
            CHECK(fixture.Get().state == State::Off);

            fixture.Send(CommandId::SelectProfile);
            CHECK(fixture.Get().state == State::ProfileStopped);
            CHECK(fixture.Start() == Result::SwitchedOffAtFurnace);
            fixture.furnace.PressOn();
            fixture.Run(ControlFixture::CYCLE);
            CHECK(fixture.Start() == Result::Accepted);
        }

        TEST_CASE("Each bad temperature reading trips its own fault")
        {
            struct Case
            {
                void (*breakIt)(Readings&);
                FaultCode expected;
            };
            const Case cases[] = {
                {[](Readings& r) { r.kilnTemp = 1201.0F; }, FaultCode::KilnTooHot},
                {[](Readings& r) { r.kilnTemp = NAN; }, FaultCode::KilnTooHot},
                {[](Readings& r) { r.kilnTemp = -20.0F; }, FaultCode::KilnTooCold},
                {[](Readings& r) { r.isKilnValid = false; }, FaultCode::KilnThermocouple},
                {[](Readings& r) { r.isCaseValid = false; }, FaultCode::CaseThermocouple},
                {[](Readings& r) { r.kilnAge = 3s; }, FaultCode::KilnReadingStale},
                {[](Readings& r) { r.caseAge = 3s; }, FaultCode::CaseReadingStale}};
            for (const Case& item : cases)
            {
                ControlFixture fixture;
                item.breakIt(fixture.furnace.readings);
                const bool isReadError = item.expected == FaultCode::KilnThermocouple || item.expected == FaultCode::CaseThermocouple;
                fixture.Run(isReadError ? ControlFixture::CYCLE * fixture.config.kilnSensor.faultLimit : ControlFixture::CYCLE);
                CHECK(fixture.Get().fault == item.expected);
            }
        }

        TEST_CASE("Each sensor has its own error limit")
        {
            for (const bool isKiln : {true, false})
            {
                CAPTURE(isKiln);
                ControlFixture fixture;
                ControlSettings settings{fixture.config, {}};
                settings.config.kilnSensor.faultLimit = isKiln ? 2U : 9U;
                settings.config.caseSensor.faultLimit = isKiln ? 9U : 2U;
                REQUIRE(fixture.mailbox.SubmitSettings(5U, settings));
                fixture.Run(ControlFixture::CYCLE);
                fixture.furnace.readings.isKilnValid = false;
                fixture.furnace.readings.isCaseValid = false;
                fixture.Run(ControlFixture::CYCLE);
                CHECK(fixture.Get().fault == FaultCode::None);
                fixture.Run(ControlFixture::CYCLE);
                CHECK(fixture.Get().fault == (isKiln ? FaultCode::KilnThermocouple : FaultCode::CaseThermocouple));
            }
        }

        TEST_CASE("The sensors are given their settings at the start, and new ones only once the heat is off")
        {
            ControlFixture fixture;
            REQUIRE(fixture.furnace.configs.size() == 1U);
            ControlSettings settings{fixture.config, {}};
            settings.config.kilnSensor.chip = Sensors::SensorChip::Max31856;
            settings.config.caseSensor.offset = 3.0F;
            REQUIRE(fixture.Configure(settings) == Result::Accepted);
            REQUIRE(fixture.furnace.configs.size() == 2U);
            CHECK(fixture.furnace.configs[1].kilnSensor.chip == Sensors::SensorChip::Max31856);
            CHECK(fixture.furnace.configs[1].caseSensor.offset == 3.0F);

            fixture.Send(CommandId::SelectManual);
            REQUIRE(fixture.SetTemp(500.0F) == Result::Accepted);
            CHECK(fixture.Configure(settings) == Result::NotAllowedNow);
            CHECK(fixture.furnace.configs.size() == 2U);
        }

        TEST_CASE("The watchdog is pulsed once every cycle, even in a fault")
        {
            ControlFixture fixture;
            const int before = fixture.furnace.watchdogPulses;
            fixture.Run(10s);
            CHECK(fixture.furnace.watchdogPulses == before + 100);
            fixture.furnace.readings.caseTemp = 200.0F;
            fixture.Run(10s);
            REQUIRE(fixture.Get().state == State::Fault);
            CHECK(fixture.furnace.watchdogPulses == before + 200);
        }

        TEST_CASE("Power is capped while the kiln is cold")
        {
            HeatRegulator regulator(ControlConfig{}, ControlFixture::MakePid());
            CHECK(regulator.Update(800.0F, 249.0F, 100ms) == doctest::Approx(50.0F));
            CHECK(regulator.Update(800.0F, 250.0F, 100ms) == doctest::Approx(100.0F));
            CHECK(regulator.Update(240.0F, 220.0F, 100ms) == doctest::Approx(50.0F));
            CHECK(regulator.IsInBand());
            CHECK(regulator.Update(240.0F, 270.0F, 100ms) == doctest::Approx(0.0F));
            CHECK_FALSE(regulator.IsInBand());
        }

        TEST_CASE("Full power far from the target, and the PID near it, without flickering between them")
        {
            HeatRegulator regulator(ControlConfig{}, ControlFixture::MakePid());
            CHECK(regulator.Update(800.0F, 774.0F, 100ms) == doctest::Approx(100.0F));
            CHECK_FALSE(regulator.IsInBand());
            CHECK(regulator.Update(800.0F, 798.0F, 100ms) == doctest::Approx(40.0F).epsilon(0.05));
            CHECK(regulator.IsInBand());
            (void)regulator.Update(800.0F, 774.0F, 100ms); // Going in takes 25, and leaving takes 2 more
            CHECK(regulator.IsInBand());
            (void)regulator.Update(800.0F, 772.0F, 100ms);
            CHECK_FALSE(regulator.IsInBand());
            (void)regulator.Update(800.0F, 774.0F, 100ms);
            CHECK_FALSE(regulator.IsInBand());
            CHECK(regulator.Update(800.0F, 826.0F, 100ms) == doctest::Approx(0.0F));
        }

        TEST_CASE("The integral doesn't build up while the output is capped")
        {
            HeatRegulator regulator(ControlConfig{}, ControlFixture::MakePid());
            for (int i = 0; i < 6000; ++i)
            {
                regulator.Update(240.0F, 220.0F, 100ms);
            }
            CHECK(regulator.Update(240.0F, 241.0F, 100ms) < 5.0F);
        }

        TEST_CASE("The control loop itself refuses new settings while heating")
        {
            ControlFixture fixture;
            Command command;
            command.id = CommandId::SelectManual;
            REQUIRE(fixture.mailbox.Submit(command));
            command.id = CommandId::SetTemp;
            command.targetTemp = 500.0F;
            REQUIRE(fixture.mailbox.Submit(command));
            fixture.Run(5s);
            REQUIRE(fixture.mailbox.GetSnapshot().state == State::ManualHolding);

            Reply reply;
            while (fixture.mailbox.TakeReply(reply))
            {
            }
            ControlSettings settings;
            settings.config.maxKilnTemp = 10.0F;
            REQUIRE(fixture.mailbox.SubmitSettings(77U, settings));
            fixture.Run(1s);
            REQUIRE(fixture.mailbox.TakeReply(reply));
            CHECK(reply.result == Result::NotAllowedNow);
            CHECK(fixture.mailbox.GetSnapshot().state == State::ManualHolding);
        }

        TEST_CASE("Heat is never on without a target, a passed check, or with a fault")
        {
            std::mt19937 random(12345U);
            const auto pick = [&](int aMax) { return static_cast<int>(random() % static_cast<unsigned>(aMax)); };
            int heatedCycles = 0;

            for (int run = 0; run < 20; ++run)
            {
                ControlFixture fixture;
                for (int i = 0; i < 5000; ++i)
                {
                    if (pick(20) == 0)
                    {
                        Command command;
                        command.id = static_cast<CommandId>(1U << static_cast<unsigned>(1 + pick(11)));
                        command.targetTemp = static_cast<float>(pick(1300));
                        command.seconds = static_cast<std::uint32_t>(pick(2000));
                        (void)fixture.mailbox.Submit(command);
                    }
                    if (pick(60) == 0)
                    {
                        (void)fixture.mailbox.SubmitLoad(0U, ControlFixture::TwoSegments());
                    }
                    if (pick(40) == 0)
                    {
                        fixture.furnace.PressOn();
                    }
                    if (pick(300) == 0)
                    {
                        fixture.furnace.readings.isK2Closed = false;
                    }
                    if (pick(fixture.furnace.readings.isLidClosed ? 400 : 20) == 0)
                    {
                        fixture.furnace.readings.isLidClosed = !fixture.furnace.readings.isLidClosed;
                    }
                    fixture.furnace.readings.caseTemp = (pick(400) == 0) ? 200.0F : 20.0F;

                    fixture.loop.Cycle(ControlFixture::CYCLE);
                    const Snapshot snapshot = fixture.Get();
                    fixture.furnace.Advance(ControlFixture::CYCLE);
                    if (fixture.furnace.ssr || fixture.furnace.poweredTime > 0us)
                    {
                        const bool isTesting = snapshot.state == State::ProfileChecking || snapshot.state == State::ManualChecking;
                        CHECK((isTesting || snapshot.hasTarget));
                        CHECK(snapshot.fault == FaultCode::None);
                        CHECK(fixture.furnace.readings.isLidClosed);
                        heatedCycles += snapshot.hasTarget ? 1 : 0;
                    }
                    if (snapshot.fault != FaultCode::None)
                    {
                        CHECK(snapshot.state == State::Fault);
                        CHECK_FALSE(fixture.furnace.k1);
                        CHECK_FALSE(fixture.furnace.k2Hold);
                    }
                    Reply reply;
                    while (fixture.mailbox.TakeReply(reply))
                    {
                    }
                }
                CHECK_FALSE(fixture.furnace.k1MovedUnderLoad);
            }
            CHECK(heatedCycles > 1000);
        }

        TEST_CASE("Every accepted command gets one reply, even when nobody collects them")
        {
            Mailbox mailbox;
            Command command;
            command.id = CommandId::Stop;
            unsigned accepted = 0U;
            while (mailbox.Submit(command))
            {
                ++accepted;
            }
            CHECK(accepted == Mailbox::MAX_COMMANDS);

            FakeFurnace furnace;
            ControlLoop loop(furnace, mailbox, ControlConfig{}, ControlFixture::MakePid());
            loop.Cycle(100ms);
            CHECK_FALSE(mailbox.Submit(command));
            Reply reply;
            unsigned replies = 0U;
            while (mailbox.TakeReply(reply))
            {
                ++replies;
            }
            CHECK(replies == accepted);
        }

        TEST_CASE("Commands from another thread are all answered")
        {
            FakeFurnace furnace;
            Mailbox mailbox;
            ControlLoop loop(furnace, mailbox, ControlConfig{}, ControlFixture::MakePid());
            std::atomic<bool> done{false};
            unsigned replies = 0U;
            std::thread network([&]
            {
                const Furnace::Profile profile = ControlFixture::TwoSegments();
                unsigned sent = 0U;
                while (replies < 500U)
                {
                    if (sent < 500U && mailbox.SubmitLoad(sent, profile))
                    {
                        ++sent;
                    }
                    Reply reply;
                    replies += mailbox.TakeReply(reply) ? 1U : 0U;
                    (void)mailbox.GetSnapshot();
                    std::this_thread::yield();
                }
                done = true;
            });
            while (!done)
            {
                loop.Cycle(100ms);
                std::this_thread::yield();
            }
            network.join();
            CHECK(replies == 500U);
        }
    }

    TEST_SUITE("Power self-test")
    {
        void StartHold(ControlFixture& aFixture)
        {
            aFixture.Send(CommandId::SelectManual);
            REQUIRE(aFixture.SetTemp(100.0F) == Result::Accepted);
        }

        TEST_CASE("Good hardware passes with exactly one K1 closure")
        {
            ControlFixture fixture;
            StartHold(fixture);
            CHECK(fixture.RunUntil(State::ManualHolding, 5s));
            fixture.Run(1s);
            CHECK(fixture.furnace.k1Closures == 1);
            CHECK_FALSE(fixture.furnace.k1MovedUnderLoad);
        }

        TEST_CASE("Each failure trips its own fault before heating")
        {
            struct Case
            {
                void (*breakIt)(FakeFurnace&);
                FaultCode expected;
            };
            const Case cases[] = {
                {[](FakeFurnace& f) { f.ssrStuckOn = true; }, FaultCode::SsrStuckOn},
                {[](FakeFurnace& f) { f.k1Welded = true; }, FaultCode::K1DidNotOpen},
                {[](FakeFurnace& f) { f.k1StuckOpen = true; }, FaultCode::K1DidNotClose},
                {[](FakeFurnace& f) { f.elementFailed = true; }, FaultCode::NoHeatingCurrent},
                {[](FakeFurnace& f) { f.k1Delay = 400ms; }, FaultCode::K1DidNotClose}};
            for (const Case& item : cases)
            {
                ControlFixture fixture;
                item.breakIt(fixture.furnace);
                StartHold(fixture);
                CHECK(fixture.RunUntil(State::Fault, 5s));
                CHECK(fixture.Get().fault == item.expected);
                CHECK_FALSE(fixture.furnace.k2Hold);
            }
        }

        TEST_CASE("The self-test checks K1's feedback itself")
        {
            const ControlConfig config;
            PowerSelfTest test(config);
            const Readings readings; // K1 always reads open
            for (int i = 0; i < 100 && test.GetStep() != PowerSelfTest::Step::Failed; ++i)
            {
                test.Update(readings, test.GetRequest(), CurrentMeter(config).GetLimits(), 100ms);
            }
            CHECK(test.GetFault() == FaultCode::K1DidNotClose);
        }

        TEST_CASE("Current while K1 says it's open fails the self-test")
        {
            const ControlConfig config;
            PowerSelfTest test(config);
            Readings readings;
            for (int i = 0; i < 100 && test.GetStep() != PowerSelfTest::Step::Failed; ++i)
            {
                readings.current = test.GetRequest().ssr.mode == SsrMode::On ? 20.0F : 0.0F;
                test.Update(readings, test.GetRequest(), CurrentMeter(config).GetLimits(), 100ms);
            }
            CHECK(test.GetFault() == FaultCode::K1NotBlocking);
        }

        TEST_CASE("Current may take up to the settling time to stop")
        {
            for (const auto& item : {std::pair{200ms, PowerSelfTest::Step::K1Blocks}, std::pair{500ms, PowerSelfTest::Step::Failed}})
            {
                const auto& decay = item.first;
                const auto& expected = item.second;
                const ControlConfig config;
                PowerSelfTest test(config);
                Readings readings;
                Millis time{0};
                while (test.GetStep() != PowerSelfTest::Step::K1Blocks && test.GetStep() != PowerSelfTest::Step::Failed)
                {
                    readings.current = (time < decay) ? 20.0F : 0.0F;
                    test.Update(readings, test.GetRequest(), CurrentMeter(config).GetLimits(), 50ms);
                    time += 50ms;
                }
                CHECK(test.GetStep() == expected);
            }
        }

        TEST_CASE("Stop cancels at every step and leaves everything off")
        {
            for (int cycles = 1; cycles < 20; ++cycles)
            {
                ControlFixture fixture;
                StartHold(fixture);
                fixture.Run(ControlFixture::CYCLE * cycles);
                fixture.Send(CommandId::Stop);
                fixture.Run(300ms);
                CHECK(fixture.Get().state == State::ManualIdle);
                CHECK_FALSE(fixture.furnace.ssr);
                CHECK_FALSE(fixture.furnace.k1);
            }
        }

        TEST_CASE("Stopping and starting straight away gives K1 time to open")
        {
            ControlFixture fixture;
            fixture.furnace.k1Delay = 250ms;
            StartHold(fixture);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            while (!fixture.furnace.ssr)
            {
                fixture.Run(ControlFixture::CYCLE);
            }
            // Both arrive in one cycle, while the SSR is on, so K1 can only start to open a cycle later
            Command command;
            command.id = CommandId::Stop;
            REQUIRE(fixture.mailbox.Submit(command));
            command.id = CommandId::SetTemp;
            command.targetTemp = 100.0F;
            REQUIRE(fixture.mailbox.Submit(command));
            fixture.Run(ControlFixture::CYCLE);
            CHECK(fixture.Get().state == State::ManualChecking);
            fixture.Run(5s);
            CHECK(fixture.Get().state == State::ManualHolding);
            CHECK(fixture.Get().fault == FaultCode::None);
        }
    }
}
