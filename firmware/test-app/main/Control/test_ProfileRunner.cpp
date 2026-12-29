#include <doctest/doctest.h>
#include "FakeFurnace.hpp"

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;

    namespace
    {
        using Position = ProfileRunner::Position;

        /// 15 minutes for each of its 2 segments
        ProfileRunner Loaded()
        {
            ProfileRunner runner;
            runner.Load(ControlFixture::TwoSegments());
            return runner;
        }

        void Complete(ProfileRunner& aRunner)
        {
            aRunner.Begin();
            (void)aRunner.Advance(15min);
            (void)aRunner.Advance(20min);
            REQUIRE(aRunner.IsCompleted());
        }
    }

    TEST_SUITE("Profile runner")
    {
        TEST_CASE("A saved place outside the profile is refused")
        {
            struct Case
            {
                std::uint16_t segment;
                Millis elapsed;
                bool expected;
            };
            for (const Case& item : {Case{0U, 0ms, true}, Case{1U, 15min - 1ms, true}, Case{1U, 15min, false}, Case{0U, -1ms, false},
                                     Case{2U, 0ms, false}, Case{9U, 0ms, false}})
            {
                CAPTURE(item.segment);
                CAPTURE(item.elapsed.count());
                ProfileRunner runner;
                RunPlace place;
                place.segment = item.segment;
                place.elapsed = item.elapsed;
                place.isInProgress = true;
                CHECK(runner.Restore(ControlFixture::TwoSegments(), place) == item.expected);
                CHECK(runner.IsLoaded() == item.expected);
            }
            ProfileRunner runner;
            CHECK_FALSE(runner.Restore(Furnace::Profile{}, RunPlace{}));
        }

        TEST_CASE("Everything about a run in progress comes back")
        {
            RunPlace saved;
            saved.segment = 1U;
            saved.elapsed = 5min;
            saved.charge = 123.0;
            saved.runTime = 40min;
            saved.waitTime = 7min;
            saved.isInProgress = true;
            saved.isMoved = true;
            saved.isEnded = true;
            ProfileRunner runner;
            REQUIRE(runner.Restore(ControlFixture::TwoSegments(), saved));
            const RunPlace place = runner.GetPlace();
            CHECK(place.segment == 1U);
            CHECK(place.elapsed == Millis(5min));
            CHECK(place.charge == 123.0);
            CHECK(place.runTime == Millis(40min));
            CHECK(place.waitTime == Millis(7min));
            CHECK(place.isInProgress);
            CHECK(place.isMoved);
            CHECK(place.isEnded);
        }

        TEST_CASE("Loading forgets everything about the last run")
        {
            for (const bool isCompleted : {true, false})
            {
                ProfileRunner runner = Loaded();
                if (isCompleted)
                {
                    Complete(runner);
                }
                else
                {
                    runner.Begin();
                }
                runner.AddRunTime(1min, true);
                runner.AddCharge(50.0);
                runner.Jump(Position{1min, 1U}, false);
                runner.Load(ControlFixture::TwoSegments());
                const RunPlace place = runner.GetPlace();
                CHECK(place.segment == 0U);
                CHECK(place.elapsed == 0ms);
                CHECK(place.charge == 0.0);
                CHECK(place.runTime == 0ms);
                CHECK(place.waitTime == 0ms);
                CHECK_FALSE(place.isInProgress);
                CHECK_FALSE(place.isMoved);
                CHECK_FALSE(runner.IsCompleted());
            }
        }

        TEST_CASE("A completed run stays completed until it's loaded again or moved")
        {
            ProfileRunner runner = Loaded();
            Complete(runner);
            CHECK(runner.GetProgress().profileElapsed == Millis(30min)); // Not the 5 minutes over
            CHECK(runner.GetTarget() == doctest::Approx(150.0F));
            runner.Load(ControlFixture::TwoSegments());
            CHECK_FALSE(runner.IsCompleted());

            Complete(runner);
            runner.Jump(Position{2min, 1U}, false);
            CHECK_FALSE(runner.IsCompleted());
            CHECK(runner.GetPlace().segment == 1U);
            runner.Begin();
            CHECK(runner.GetPlace().elapsed == Millis(2min));
        }

        TEST_CASE("A new run counts from zero")
        {
            ProfileRunner runner = Loaded();
            runner.Begin();
            runner.AddRunTime(10min, true);
            runner.AddCharge(50.0);
            runner.ScaleCharge(2.0);
            CHECK(runner.GetPlace().charge == 100.0);
            CHECK(runner.GetPlace().waitTime == Millis(10min));
            (void)runner.Advance(10min);

            // Back to near the beginning
            runner.Jump(Position{0ms, 0U}, false);
            CHECK(runner.GetPlace().isMoved);
            runner.Begin();
            CHECK(runner.GetRunNumber() == 2U);
            CHECK(runner.GetPlace().charge == 0.0);
            CHECK(runner.GetPlace().waitTime == 0ms);
            CHECK_FALSE(runner.GetPlace().isMoved);
        }

        TEST_CASE("Only a run in progress moves forward or counts time stopped")
        {
            ProfileRunner runner = Loaded();
            (void)runner.Advance(5min);
            runner.AddStoppedTime(5min);
            CHECK(runner.GetPlace().elapsed == 0ms);
            CHECK(runner.GetPlace().stoppedTime == 0ms);

            runner.Begin();
            (void)runner.Advance(15min);
            CHECK(runner.GetPlace().segment == 1U);
            CHECK(runner.GetPlace().elapsed == 0ms);

            runner.AddStoppedTime(1h - 1ms);
            CHECK_FALSE(runner.GetPlace().isEnded);
            runner.AddStoppedTime(1ms);
            CHECK(runner.GetPlace().isEnded);
        }

        TEST_CASE("A time is found in the right segment, up to the end")
        {
            const ProfileRunner runner = Loaded();
            Position position;
            REQUIRE(runner.FindTime(15min - 1ms, position));
            CHECK(position.segment == 0U);
            REQUIRE(runner.FindTime(15min, position));
            CHECK(position.segment == 1U);
            CHECK(position.elapsed == 0ms);
            CHECK(runner.FindTime(30min - 1ms, position));
            CHECK_FALSE(runner.FindTime(30min, position));
            CHECK_FALSE(runner.FindTime(24h, position));
        }
    }

    TEST_SUITE("Mode controller")
    {
        struct ModeFixture
        {
            ModeController mode{ControlConfig{}};

            ModeFixture()
            {
                mode.UpdateLid(true, 10s);
            }

            Result Send(CommandId anId, float aTarget = 0.0F, std::uint32_t someSeconds = 0U)
            {
                Command command;
                command.id = anId;
                command.targetTemp = aTarget;
                command.seconds = someSeconds;
                const Furnace::Profile profile = ControlFixture::TwoSegments();
                return mode.Apply(command, &profile, true);
            }

            void Hold()
            {
                (void)Send(CommandId::SelectManual);
                REQUIRE(Send(CommandId::SetTemp, 100.0F) == Result::Accepted);
                mode.OnCheckPassed();
                REQUIRE(mode.GetState() == State::ManualHolding);
            }

            void Run()
            {
                REQUIRE(Send(CommandId::Start) == Result::Accepted);
                mode.OnCheckPassed();
                REQUIRE(mode.GetState() == State::ProfileRunning);
            }
        };

        TEST_CASE("A hold's time carries on through a pause, but its energy doesn't, and a new hold starts at zero")
        {
            ModeFixture fixture;
            fixture.Hold();
            CHECK(fixture.mode.GetHoldCharge() == 0.0);
            fixture.mode.AddUsage(1s, 5.0);
            fixture.mode.UpdateLid(false, 100ms);
            REQUIRE(fixture.mode.GetState() == State::ManualPaused);
            fixture.mode.AddUsage(1s, 3.0);
            CHECK(fixture.mode.GetHoldCharge() == 5.0);
            CHECK(fixture.mode.GetHoldTime() == Millis(2s));
            fixture.mode.UpdateLid(true, 1999ms);
            CHECK(fixture.mode.GetState() == State::ManualPaused);
            fixture.mode.UpdateLid(true, 1ms);
            CHECK(fixture.mode.GetState() == State::ManualChecking);
            fixture.mode.OnCheckPassed();
            CHECK(fixture.mode.GetHoldCharge() == 5.0);
            CHECK(fixture.mode.GetHoldNumber() == 1U);

            (void)fixture.Send(CommandId::Stop);
            fixture.Hold();
            CHECK(fixture.mode.GetHoldCharge() == 0.0);
            CHECK(fixture.mode.GetHoldNumber() == 2U);
        }

        TEST_CASE("The lid's time limit is exact")
        {
            ModeFixture fixture;
            fixture.Hold();
            fixture.mode.UpdateLid(false, 15min - 1ms);
            CHECK(fixture.mode.GetPauseTimeLeft() == 1ms);
            CHECK_FALSE(fixture.mode.HasLidTimedOut());
            fixture.mode.UpdateLid(false, 1ms);
            CHECK(fixture.mode.GetState() == State::ManualIdle);
            CHECK(fixture.mode.HasLidTimedOut());
        }

        TEST_CASE("Each start waits for the temperature again, without the margin")
        {
            ModeFixture fixture;
            REQUIRE(fixture.Send(CommandId::Load) == Result::Accepted);
            fixture.Run();
            // The profile starts at 20, and may be 25 away
            (void)fixture.mode.Update(100ms, 45.0F);
            CHECK_FALSE(fixture.mode.IsWaiting());
            (void)fixture.mode.Update(100ms, 46.5F);
            CHECK_FALSE(fixture.mode.IsWaiting());
            (void)fixture.Send(CommandId::Stop);
            (void)fixture.mode.Update(100ms, 46.5F);
            fixture.Run();
            (void)fixture.mode.Update(100ms, 46.5F);
            CHECK(fixture.mode.IsWaiting());
        }

        TEST_CASE("A completed profile can be left, paused, and moved without looking complete")
        {
            ModeFixture fixture;
            REQUIRE(fixture.Send(CommandId::Load) == Result::Accepted);
            fixture.Run();
            (void)fixture.mode.Update(15min, 20.0F);
            (void)fixture.mode.Update(15min, 100.0F);
            REQUIRE(fixture.mode.GetState() == State::ProfileCompleted);

            SUBCASE("Coming back to it is at the beginning")
            {
                (void)fixture.Send(CommandId::Off);
                (void)fixture.Send(CommandId::SelectProfile);
                CHECK(fixture.mode.GetState() == State::ProfileReady);
                CHECK(fixture.mode.GetProgress().placeSegment == 1U);
                CHECK(fixture.mode.GetProgress().profileElapsed == 0ms);
            }
            SUBCASE("Moving a paused start and then stopping leaves it ready")
            {
                REQUIRE(fixture.Send(CommandId::Start) == Result::Accepted);
                fixture.mode.UpdateLid(false, 100ms);
                REQUIRE(fixture.mode.GetState() == State::ProfilePaused);
                REQUIRE(fixture.Send(CommandId::Jump, 0.0F, 60U) == Result::Accepted);
                (void)fixture.Send(CommandId::Stop);
                CHECK(fixture.mode.GetState() == State::ProfileReady);
            }
        }

        TEST_CASE("Targets and start temperatures at the limits are accepted")
        {
            for (const auto& item : {std::pair{20.0F, true}, std::pair{1200.0F, true}, std::pair{19.9F, false}, std::pair{1200.1F, false}})
            {
                const float target = item.first;
                const bool expected = item.second;
                CAPTURE(target);
                ModeFixture fixture;
                (void)fixture.Send(CommandId::SelectManual);
                CHECK(fixture.Send(CommandId::SetTemp, target) == (expected ? Result::Accepted : Result::TargetOutOfRange));
            }
            for (const auto& item : {std::pair{-10.0F, true}, std::pair{1200.0F, true}, std::pair{-10.1F, false}, std::pair{1200.1F, false}})
            {
                const float start = item.first;
                const bool expected = item.second;
                CAPTURE(start);
                ModeFixture fixture;
                Furnace::Profile profile = ControlFixture::TwoSegments();
                profile.startTemp = start;
                Command command;
                command.id = CommandId::Load;
                CHECK(fixture.mode.Apply(command, &profile, true) == (expected ? Result::Accepted : Result::InvalidProfile));
            }
        }

        TEST_CASE("Commands for other parts of the control loop aren't accepted here")
        {
            ModeFixture fixture;
            fixture.Hold();
            CHECK(fixture.Send(CommandId::CalibrateCurrent) == Result::NotAllowedNow);
            CHECK(fixture.Send(CommandId::LearnCurrent) == Result::NotAllowedNow);
            CHECK(fixture.mode.GetState() == State::ManualHolding);
        }
    }
}
