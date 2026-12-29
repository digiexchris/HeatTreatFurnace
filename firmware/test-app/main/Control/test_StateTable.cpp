#include <doctest/doctest.h>
#include "FakeFurnace.hpp"

#include <cmath>
#include <string>
#include <utility>

namespace HeatTreatFurnace::Test
{
    namespace
    {
        constexpr Result OK = Result::Accepted;
        constexpr Result NO = Result::NotAllowedNow;

        /// Reaches a state through commands alone
        void GoTo(ModeController& aMode, const Furnace::Profile& aProfile, State aState)
        {
            const auto send = [&](CommandId anId)
            {
                Command command;
                command.id = anId;
                command.targetTemp = 100.0F;
                REQUIRE(aMode.Apply(command, &aProfile, true) == OK);
            };

            switch (aState)
            {
            case State::Off:
                break;
            case State::ProfileEmpty:
                send(CommandId::SelectProfile);
                break;
            case State::ProfileReady:
                send(CommandId::Load);
                break;
            case State::ProfileChecking:
                send(CommandId::Load);
                send(CommandId::Start);
                break;
            case State::ProfileRunning:
                GoTo(aMode, aProfile, State::ProfileChecking);
                aMode.OnCheckPassed();
                break;
            case State::ProfilePaused:
                GoTo(aMode, aProfile, State::ProfileRunning);
                aMode.UpdateLid(false, Millis{100});
                break;
            case State::ManualPaused:
                GoTo(aMode, aProfile, State::ManualHolding);
                aMode.UpdateLid(false, Millis{100});
                break;
            case State::ProfileStopped:
                GoTo(aMode, aProfile, State::ProfileRunning);
                send(CommandId::Stop);
                break;
            case State::ProfileCompleted:
                GoTo(aMode, aProfile, State::ProfileRunning);
                aMode.Update(std::chrono::hours(10), aMode.GetRunner().GetTarget());
                aMode.Update(std::chrono::hours(10), aMode.GetRunner().GetTarget());
                break;
            case State::ManualIdle:
                send(CommandId::SelectManual);
                break;
            case State::ManualChecking:
                send(CommandId::SelectManual);
                send(CommandId::SetTemp);
                break;
            case State::ManualHolding:
                GoTo(aMode, aProfile, State::ManualChecking);
                aMode.OnCheckPassed();
                break;
            case State::Fault:
                aMode.OnFault();
                break;
            }
            REQUIRE(aMode.GetState() == aState);
        }

        struct Row
        {
            State from;
            State load;
            State clear;
            State start;
            State setTemp;
            State stop;
            State off;
            State profile;
            State manual;
            State jump = static_cast<State>(255);
        };

        /// Not a state the table can reach: marks a refused command
        constexpr State X = static_cast<State>(255);
    }

    TEST_SUITE("Control state table")
    {
        TEST_CASE("Every state and command gives the agreed result")
        {
            constexpr State Off = State::Off;
            constexpr State ProfileEmpty = State::ProfileEmpty;
            constexpr State ProfileReady = State::ProfileReady;
            constexpr State ProfileChecking = State::ProfileChecking;
            constexpr State ProfileRunning = State::ProfileRunning;
            constexpr State ProfilePaused = State::ProfilePaused;
            constexpr State ProfileStopped = State::ProfileStopped;
            constexpr State ProfileCompleted = State::ProfileCompleted;
            constexpr State ManualIdle = State::ManualIdle;
            constexpr State ManualChecking = State::ManualChecking;
            constexpr State ManualHolding = State::ManualHolding;
            constexpr State ManualPaused = State::ManualPaused;
            constexpr State Fault = State::Fault;
            const Row rows[] = {
                // from            load          clear         start            setTemp         stop              off    profile           manual      jump
                {Off, ProfileReady, X, X, X, Off, Off, ProfileEmpty, ManualIdle},
                {ProfileEmpty, ProfileReady, X, X, X, ProfileEmpty, Off, ProfileEmpty, ManualIdle},
                {ProfileReady, ProfileReady, ProfileEmpty, ProfileChecking, X, ProfileReady, Off, ProfileReady, ManualIdle, ProfileReady},
                {ProfileChecking, X, X, X, X, ProfileReady, Off, ProfileChecking, ManualIdle},
                {ProfileRunning, X, X, X, X, ProfileStopped, Off, ProfileRunning, ManualIdle, ProfileRunning},
                {ProfilePaused, X, X, X, X, ProfileStopped, Off, ProfilePaused, ManualIdle, ProfilePaused},
                {ProfileStopped, ProfileReady, ProfileEmpty, ProfileChecking, X, ProfileStopped, Off, ProfileStopped, ManualIdle, ProfileStopped},
                {ProfileCompleted, ProfileReady, ProfileEmpty, ProfileChecking, X, ProfileCompleted, Off, ProfileCompleted, ManualIdle, ProfileReady},
                {ManualIdle, ProfileReady, X, X, ManualChecking, ManualIdle, Off, ProfileEmpty, ManualIdle},
                {ManualChecking, X, X, X, ManualChecking, ManualIdle, Off, ProfileEmpty, ManualChecking},
                {ManualHolding, X, X, X, ManualHolding, ManualIdle, Off, ProfileEmpty, ManualHolding},
                {ManualPaused, X, X, X, X, ManualIdle, Off, ProfileEmpty, ManualPaused},
                {Fault, X, X, X, X, Fault, Fault, X, X},
            };
            const Furnace::Profile profile = ControlFixture::TwoSegments();

            for (const Row& row : rows)
            {
                const std::pair<CommandId, State> cases[] = {
                    {CommandId::Load, row.load}, {CommandId::Clear, row.clear}, {CommandId::Start, row.start},
                    {CommandId::SetTemp, row.setTemp}, {CommandId::Stop, row.stop}, {CommandId::Off, row.off},
                    {CommandId::SelectProfile, row.profile}, {CommandId::SelectManual, row.manual}, {CommandId::Jump, row.jump}};

                for (const auto& item : cases)
                {
                    const auto& id = item.first;
                    const auto& expected = item.second;
                    CAPTURE(static_cast<int>(row.from));
                    CAPTURE(static_cast<int>(id));
                    ModeController mode{ControlConfig{}};
                    GoTo(mode, profile, row.from);
                    Command command;
                    command.id = id;
                    command.targetTemp = 100.0F;
                    const bool offered = (ModeController::GetAllowed(row.from) & ToBit(id)) != 0U;
                    const Result result = mode.Apply(command, &profile, true);

                    if (expected == X)
                    {
                        CHECK(result == (row.from == Fault ? Result::FaultActive : NO));
                        CHECK(mode.GetState() == row.from);
                        CHECK_FALSE(offered);
                    }
                    else
                    {
                        CHECK(result == OK);
                        CHECK(mode.GetState() == expected);
                        CHECK(offered);
                    }
                }
            }
        }

        TEST_CASE("The current sensor can only be calibrated while heating")
        {
            for (int i = 0; i <= static_cast<int>(State::Fault); ++i)
            {
                const State state = static_cast<State>(i);
                const bool isHeating = state == State::ProfileRunning || state == State::ManualHolding;
                CHECK(((ModeController::GetAllowed(state) & ToBit(CommandId::CalibrateCurrent)) != 0U) == isHeating);
            }
        }

        TEST_CASE("Control settings can only change while nothing is heating or being tested")
        {
            for (int i = 0; i <= static_cast<int>(State::Fault); ++i)
            {
                const State state = static_cast<State>(i);
                CAPTURE(i);
                const bool isBusy = state == State::ProfileRunning || state == State::ManualHolding || state == State::ProfileChecking || state == State::ManualChecking ||
                                    state == State::ProfilePaused || state == State::ManualPaused;
                CHECK(((ModeController::GetAllowed(state) & ToBit(CommandId::Configure)) != 0U) == !isBusy);
            }
        }

        TEST_CASE("Starting needs the furnace switched on, but nothing else does")
        {
            const Furnace::Profile profile = ControlFixture::TwoSegments();
            const State states[] = {State::Off, State::ProfileEmpty, State::ProfileReady, State::ProfileChecking, State::ProfileRunning,
                                    State::ProfileStopped, State::ProfileCompleted, State::ManualIdle, State::ManualChecking,
                                    State::ManualHolding, State::ProfilePaused, State::ManualPaused, State::Fault};
            const CommandId ids[] = {CommandId::Load, CommandId::Clear, CommandId::Start, CommandId::SetTemp, CommandId::Stop,
                                     CommandId::Off, CommandId::SelectProfile, CommandId::SelectManual, CommandId::Jump};
            for (const State state : states)
            {
                CAPTURE(static_cast<int>(state));
                CHECK(ModeController::GetAvailable(state, true, true) == ModeController::GetAllowed(state));
                for (const CommandId id : ids)
                {
                    CAPTURE(static_cast<int>(id));
                    ModeController mode{ControlConfig{}};
                    GoTo(mode, profile, state);
                    Command command;
                    command.id = id;
                    command.targetTemp = 100.0F;
                    const bool isAllowed = (ModeController::GetAllowed(state) & ToBit(id)) != 0U;
                    const bool isOffered = (ModeController::GetAvailable(state, false, true) & ToBit(id)) != 0U;
                    const bool startsHeating = id == CommandId::Start || (id == CommandId::SetTemp && state == State::ManualIdle);
                    CHECK(isOffered == (isAllowed && !startsHeating));

                    const Result result = mode.Apply(command, &profile, false);
                    CHECK((result == OK) == isOffered);
                    CHECK((result == Result::SwitchedOffAtFurnace) == (isAllowed && startsHeating));
                    if (result != OK)
                    {
                        CHECK(mode.GetState() == state);
                    }
                }
            }
        }

        TEST_CASE("Stopping a check goes back to where it started")
        {
            const Furnace::Profile profile = ControlFixture::TwoSegments();
            for (const State state : {State::ProfileStopped, State::ProfileCompleted})
            {
                ModeController mode{ControlConfig{}};
                GoTo(mode, profile, state);
                Command command;
                command.id = CommandId::Start;
                REQUIRE(mode.Apply(command, nullptr, true) == OK);
                mode.Stop();
                CHECK(mode.GetState() == state);
            }
        }

        TEST_CASE("Invalid profiles and temperatures are refused")
        {
            ControlFixture fixture;
            CHECK(fixture.Load(Furnace::Profile{}) == Result::InvalidProfile);
            CHECK(fixture.Load(ControlFixture::MakeProfile({{1201.0F, 0, 0}})) == Result::InvalidProfile);
            CHECK(fixture.Load(ControlFixture::MakeProfile({{500.0F, -1, 0}})) == Result::InvalidProfile);
            CHECK(fixture.Get().state == State::Off);
            CHECK(fixture.Send(CommandId::SelectManual) == OK);
            CHECK(fixture.SetTemp(1200.5F) == Result::TargetOutOfRange);
            CHECK(fixture.SetTemp(NAN) == Result::TargetOutOfRange);
            CHECK(fixture.Get().state == State::ManualIdle);
        }

        TEST_CASE("Every state and sensor error has its own name")
        {
            const std::pair<State, const char*> states[] = {
                {State::Off, "Off"}, {State::ProfileEmpty, "Profile, none loaded"}, {State::ProfileReady, "Profile ready"},
                {State::ProfileChecking, "power self-test"}, {State::ProfileRunning, "Profile running"}, {State::ProfilePaused, "Profile paused"},
                {State::ProfileStopped, "Profile stopped"}, {State::ProfileCompleted, "Profile completed"}, {State::ManualIdle, "Manual idle"},
                {State::ManualChecking, "power self-test"}, {State::ManualHolding, "Manual holding"}, {State::ManualPaused, "Manual paused"},
                {State::Fault, "Fault"}, {static_cast<State>(200), "Unknown"}};
            for (const auto& state : states)
            {
                CHECK(std::string(ToText(state.first)) == state.second);
            }
            const std::pair<SensorError, const char*> errors[] = {{SensorError::None, ""}, {SensorError::OpenCircuit, "open circuit"},
                                                                  {SensorError::ShortToGround, "shorted to ground"}, {SensorError::ShortToSupply, "shorted to the supply"}};
            for (const auto& error : errors)
            {
                CHECK(std::string(ToText(error.first)) == error.second);
            }
        }
    }
}
