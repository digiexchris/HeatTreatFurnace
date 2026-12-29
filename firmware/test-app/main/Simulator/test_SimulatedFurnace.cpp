#include <doctest/doctest.h>

#include "../Control/FakeFurnace.hpp"
#include "SimulatedFurnace.hpp"
#include "SimulatorConfig.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using ::Furnace::SimulatedCondition;
    using ::Furnace::SimulatedFault;

    namespace
    {
        /// The firmware's control loop on the simulated furnace, with the main power on
        struct Rig
        {
            static constexpr Millis CYCLE{100};

            Simulator::SimulatedFurnace furnace;
            Mailbox mailbox;
            ControlLoop loop;
            std::uint32_t ticket = 0U;

            explicit Rig(const ControlConfig& aConfig = {})
                : loop(furnace, mailbox, aConfig, ControlFixture::MakePid())
            {
                Run(1s);
                furnace.PressButton(true);
                Run(1s);
            }

            void Run(Millis aTime)
            {
                for (Millis time{0}; time < aTime; time += CYCLE)
                {
                    furnace.Advance(CYCLE);
                    loop.Cycle(CYCLE);
                }
            }

            [[nodiscard]] Snapshot Get() const { return mailbox.GetSnapshot(); }

            template <typename Condition>
            Millis TimeUntil(Condition aCondition, Millis aLimit)
            {
                Millis time{0};
                while (time < aLimit && !aCondition())
                {
                    Run(CYCLE);
                    time += CYCLE;
                }
                return time;
            }

            bool RunUntil(State aState, Millis aLimit)
            {
                return TimeUntil([this, aState] { return Get().state == aState; }, aLimit) < aLimit;
            }

            /// Returns the fault, or none after the limit
            FaultCode RunToFault(Millis aLimit)
            {
                TimeUntil([this] { return Get().fault != FaultCode::None; }, aLimit);
                return Get().fault;
            }

            Result Send(CommandId anId, float aTemp = 0.0F, std::uint32_t aSeconds = 0U)
            {
                Command command;
                command.id = anId;
                command.targetTemp = aTemp;
                command.seconds = aSeconds;
                command.ticket = ++ticket;
                REQUIRE(mailbox.Submit(command));
                return TakeReply();
            }

            Result Load(const Furnace::Profile& aProfile)
            {
                REQUIRE(mailbox.SubmitLoad(++ticket, aProfile));
                return TakeReply();
            }

            void Hold(float aTemp)
            {
                REQUIRE(Send(CommandId::SelectManual) == Result::Accepted);
                REQUIRE(Send(CommandId::SetTemp, aTemp) == Result::Accepted);
            }

            void Start(const Furnace::Profile& aProfile)
            {
                REQUIRE(Load(aProfile) == Result::Accepted);
                REQUIRE(Send(CommandId::Start) == Result::Accepted);
            }

        private:
            Result TakeReply()
            {
                Run(CYCLE);
                Reply reply;
                REQUIRE(mailbox.TakeReply(reply));
                return reply.result;
            }
        };

        const Furnace::Profile QUICK = ControlFixture::MakeProfile({{100.0F, 300, 120}, {150.0F, 300, 120}});
    }

    TEST_SUITE("Simulated furnace")
    {
        TEST_CASE("Element current falls with heat, wear, and line voltage")
        {
            Rig rig;
            rig.Hold(1000.0F);
            REQUIRE(rig.RunUntil(State::ManualHolding, 5s));
            rig.Run(10s);
            CHECK(rig.furnace.Read().ssr.onCurrent == doctest::Approx(30.0F));
            rig.furnace.SetCondition(SimulatedCondition::LineVoltage, 90.0F);
            rig.Run(6s);
            CHECK(rig.furnace.Read().ssr.onCurrent == doctest::Approx(27.0F));
            rig.furnace.SetCondition(SimulatedCondition::LineVoltage, 100.0F);
            rig.furnace.SetCondition(SimulatedCondition::ElementWear, 10.0F);
            rig.Run(6s);
            CHECK(rig.furnace.Read().ssr.onCurrent == doctest::Approx(27.0F));
            rig.furnace.SetCondition(SimulatedCondition::ElementWear, 0.0F);
            for (const auto& item : {std::pair{300.0F, 1.0F}, {500.0F, 1.01F}, {750.0F, 1.025F}})
            {
                const auto& temp = item.first;
                const auto& resistance = item.second;
                CAPTURE(temp);
                rig.TimeUntil([&rig, temp] { return rig.furnace.GetKilnTemp() >= temp; }, 3h);
                rig.Run(5s); // Time for the next check
                CHECK(rig.furnace.Read().ssr.onCurrent == doctest::Approx(30.0F / resistance).epsilon(0.001));
            }
            rig.TimeUntil([&rig] { return rig.furnace.GetKilnTemp() >= 995.0F; }, 3h);
            rig.Run(10min);
            CHECK(rig.Get().fault == FaultCode::None);
            CHECK(rig.furnace.Read().ssr.onCurrent == doctest::Approx(30.0F / 1.04F).epsilon(0.002));
        }

        TEST_CASE("Conditions stay within their limits")
        {
            Simulator::SimulatedFurnace furnace;
            furnace.SetCondition(SimulatedCondition::HeatCapacity, 0.0F);
            CHECK(furnace.GetCondition(SimulatedCondition::HeatCapacity) == 5.0F);
            furnace.SetCondition(SimulatedCondition::HeatCapacity, std::numeric_limits<float>::quiet_NaN());
            CHECK(furnace.GetCondition(SimulatedCondition::HeatCapacity) == 5.0F);

            const auto readAll = [&furnace]
            {
                std::vector<float> values;
                for (std::size_t i = 0; i <= Simulator::Config::CONDITION_COUNT; ++i) // And the first one it can't set
                {
                    values.push_back(furnace.GetCondition(static_cast<SimulatedCondition>(i)));
                }
                return values;
            };
            const std::vector<float> before = readAll();
            furnace.SetCondition(static_cast<SimulatedCondition>(Simulator::Config::CONDITION_COUNT), 1.0F);
            furnace.SetCondition(static_cast<SimulatedCondition>(100), 1.0F);
            furnace.SetCondition(static_cast<SimulatedCondition>(-1), 1.0F);
            CHECK(readAll() == before);
        }

        TEST_CASE("A broken thermocouple keeps its last reading, which gets older, and starts again once repaired")
        {
            Simulator::SimulatedFurnace furnace;
            furnace.SetCondition(SimulatedCondition::RoomTemp, 30.0F);
            const auto run = [&furnace](Millis aTime)
            {
                for (Millis time{0}; time < aTime; time += 100ms)
                {
                    furnace.Advance(100ms);
                }
                return furnace.Read();
            };
            Readings before = run(1s);
            CHECK(before.isKilnValid);
            CHECK(before.isCaseValid);
            CHECK(before.kilnError == SensorError::None);
            CHECK(before.caseError == SensorError::None);
            CHECK(before.kilnAge == 0ms);
            CHECK(before.caseAge == 0ms);

            furnace.SetFault(SimulatedFault::KilnThermocouple, true);
            furnace.SetFault(SimulatedFault::CaseThermocouple, true);
            furnace.SetCondition(SimulatedCondition::RoomTemp, 60.0F); // Warms the kiln and case
            const Readings broken = run(100s);
            CHECK_FALSE(broken.isKilnValid);
            CHECK_FALSE(broken.isCaseValid);
            CHECK(broken.kilnError == SensorError::OpenCircuit);
            CHECK(broken.caseError == SensorError::OpenCircuit);
            CHECK(broken.kilnAge == 100s);
            CHECK(broken.caseAge == 100s);
            CHECK(broken.kilnTemp == before.kilnTemp);
            CHECK(broken.caseTemp == before.caseTemp);

            furnace.SetFault(SimulatedFault::KilnThermocouple, false);
            const Readings half = run(100ms);
            CHECK(half.isKilnValid);
            CHECK(half.kilnError == SensorError::None);
            CHECK(half.kilnAge == 0ms);
            CHECK(half.kilnTemp > before.kilnTemp);
            CHECK_FALSE(half.isCaseValid);
            CHECK(half.caseAge > 100s);
            furnace.SetFault(SimulatedFault::CaseThermocouple, false);
            CHECK(run(100ms).caseTemp > before.caseTemp + 20.0F);
            CHECK(furnace.GetFaults() == 0U);
        }

        TEST_CASE("Readings are right before the first cycle")
        {
            Simulator::SimulatedFurnace furnace;
            const Readings readings = furnace.Read();
            CHECK(readings.kilnTemp == doctest::Approx(20.0F));
            CHECK(readings.caseTemp == doctest::Approx(20.0F));
            CHECK(readings.boardTemp == doctest::Approx(25.0F));
            CHECK(readings.isKilnValid);
            CHECK(readings.isCaseValid);
            CHECK(readings.isLidClosed);
            CHECK_FALSE(readings.isK1Closed);
            CHECK_FALSE(readings.isK2Closed);
        }

        TEST_CASE("The highest current is reported once, and the mains is timed while current flows")
        {
            Simulator::SimulatedFurnace furnace;
            furnace.SetK2Hold(true);
            furnace.SetK1(true);
            furnace.Advance(100ms);
            furnace.PressButton(true);
            for (int i = 0; i < 5; ++i)
            {
                furnace.Advance(100ms);
            }
            Readings readings = furnace.Read();
            CHECK(readings.isK1Closed);
            CHECK(readings.isK2Closed);
            CHECK(readings.current == 0.0F);
            CHECK(readings.peakCurrent == 0.0F);
            CHECK(readings.mainsCycle == 0us);

            SsrCommand on;
            on.mode = SsrMode::On;
            furnace.SetSsr(on);
            furnace.Advance(100ms);
            readings = furnace.Read();
            CHECK(readings.current == doctest::Approx(30.0F));
            CHECK(readings.peakCurrent == doctest::Approx(30.0F));
            CHECK(readings.mainsCycle == 16666us);
            furnace.SetSsr(SsrCommand{});
            furnace.Advance(100ms);
            readings = furnace.Read();
            CHECK(readings.current == 0.0F);
            CHECK(readings.peakCurrent == doctest::Approx(30.0F)); // Since the last reading
            furnace.Advance(100ms);
            CHECK(furnace.Read().peakCurrent == 0.0F);

            furnace.PressButton(false);
            furnace.Advance(100ms);
            furnace.Advance(100ms);
            CHECK_FALSE(furnace.Read().isK2Closed);
        }

        TEST_CASE("Each simulated fault can be set and cleared on its own")
        {
            Simulator::SimulatedFurnace furnace;
            furnace.SetFault(SimulatedFault::CaseOverheated, true);
            furnace.SetFault(SimulatedFault::StartButtonStuck, true);
            furnace.Advance(100ms);
            CHECK(furnace.Read().caseTemp == 90.0F);
            CHECK(furnace.Read().stuckButton == StuckButton::Start);
            furnace.SetFault(SimulatedFault::CaseOverheated, false);
            CHECK(furnace.GetFaults() == 1U << static_cast<unsigned>(SimulatedFault::StartButtonStuck));
            furnace.Advance(100ms);
            CHECK(furnace.Read().caseTemp == doctest::Approx(20.0F));
            CHECK(furnace.Read().stuckButton == StuckButton::Start);
            furnace.SetFault(SimulatedFault::StartButtonStuck, false);
            furnace.Advance(100ms);
            CHECK(furnace.Read().stuckButton == StuckButton::None);

            furnace.SetFault(SimulatedFault::K1StuckClosed, true);
            furnace.Advance(100ms);
            CHECK(furnace.Read().isK1Closed);
            CHECK_FALSE(furnace.Read().isK2Closed);
            furnace.SetFault(SimulatedFault::K2StuckClosed, true);
            furnace.Advance(100ms);
            CHECK(furnace.Read().isK2Closed);
            furnace.SetFault(SimulatedFault::SsrStuckOn, true);
            furnace.Advance(100ms);
            CHECK(furnace.Read().current == doctest::Approx(30.0F));
            furnace.SetFault(SimulatedFault::ElementFailed, true);
            furnace.Advance(100ms);
            CHECK(furnace.Read().current == 0.0F);
            furnace.SetFault(SimulatedFault::ElementFailed, false);
            for (int i = 0; i < 600; ++i)
            {
                furnace.Advance(100ms);
            }
            CHECK(furnace.Read().kilnTemp > 45.0F);
            furnace.SetFault(SimulatedFault::KilnThermocoupleDisplaced, true);
            for (int i = 0; i < 600; ++i)
            {
                furnace.Advance(100ms);
            }
            CHECK(furnace.Read().kilnTemp < 25.0F);
            CHECK(furnace.GetKilnTemp() > 70.0F);
        }

        TEST_CASE("The board is warmer than the room, and follows the case")
        {
            Rig rig;
            Readings cold = rig.furnace.Read();
            CHECK(cold.boardTemp == doctest::Approx(25.0F).epsilon(0.01));
            CHECK(cold.caseTemp == doctest::Approx(20.0F).epsilon(0.01));
            rig.Hold(800.0F);
            rig.TimeUntil([&rig] { return rig.furnace.GetKilnTemp() >= 790.0F; }, 3h);
            const Readings hot = rig.furnace.Read();
            CHECK(hot.caseTemp > 40.0F);
            CHECK(hot.boardTemp > cold.boardTemp + 10.0F);
            CHECK(hot.boardTemp < hot.caseTemp);
        }

        TEST_CASE("A stuck SSR and a failed element are found at every window, and good parts never trip")
        {
            for (const Millis window : {50ms, 100ms, 2000ms, 60000ms, 600000ms})
            {
                for (const SimulatedFault fault : {SimulatedFault::SsrStuckOn, SimulatedFault::ElementFailed})
                {
                    CAPTURE(window.count());
                    CAPTURE(static_cast<int>(fault));
                    ControlConfig config;
                    config.ssrWindow = window;
                    Rig rig(config);
                    rig.Hold(200.0F); // At 50% power, being cold
                    CHECK(rig.RunToFault(5min) == FaultCode::None);
                    rig.furnace.SetFault(fault, true);
                    // Neither shows until the SSR should next be the other way, up to a window later
                    CHECK(rig.RunToFault(window + 30s) == (fault == SimulatedFault::SsrStuckOn ? FaultCode::SsrStuckOn : FaultCode::NoHeatingCurrent));
                }
            }
        }

        TEST_CASE("Pulses too short to measure are never a fault, but a failed element still is")
        {
            ControlConfig config;
            config.ssrWindow = 50ms; // Holding a low temperature needs less than one cycle in most windows
            Rig rig(config);
            rig.Hold(100.0F);
            CHECK(rig.RunToFault(30min) == FaultCode::None);
            CHECK(rig.furnace.GetKilnTemp() == doctest::Approx(100.0F).epsilon(0.03));
            rig.furnace.SetFault(SimulatedFault::ElementFailed, true);
            CHECK(rig.RunToFault(1min) == FaultCode::NoHeatingCurrent);
        }

        TEST_CASE("Parts that switch just within their time pass, and just outside it trip")
        {
            struct Case
            {
                SimulatedCondition part;
                float inside;
                float outside;
                FaultCode fault;
            };
            // The SSR's 20 ms includes waiting for the mains to cross zero, up to 8.3 ms
            for (const Case& item : {Case{SimulatedCondition::SsrDelay, 11.0F, 70.0F, FaultCode::NoHeatingCurrent}, Case{SimulatedCondition::K1Delay, 200.0F, 400.0F, FaultCode::K1DidNotClose}})
            {
                CAPTURE(static_cast<int>(item.part));
                Rig good;
                good.furnace.SetCondition(item.part, item.inside);
                good.Hold(200.0F);
                CHECK(good.RunToFault(5min) == FaultCode::None);
                CHECK(good.Get().state == State::ManualHolding);

                Rig slow;
                slow.furnace.SetCondition(item.part, item.outside);
                slow.Hold(200.0F);
                const FaultCode found = slow.RunToFault(1min);
                // A slow SSR misses its on check and its off check, and either can be counted first
                CHECK((found == item.fault || (item.part == SimulatedCondition::SsrDelay && found == FaultCode::SsrStuckOn)));
            }

            for (const bool isSlow : {false, true})
            {
                CAPTURE(isSlow);
                Rig rig;
                rig.furnace.SetCondition(SimulatedCondition::K2Delay, isSlow ? 500.0F : 150.0F);
                rig.furnace.SetFault(SimulatedFault::CaseOverheated, true);
                REQUIRE(rig.RunToFault(5s) == FaultCode::CaseTooHot);
                rig.furnace.SetFault(SimulatedFault::CaseOverheated, false);
                CHECK(rig.furnace.Read().isK2Closed == true);
                rig.Run(300ms);
                CHECK(rig.furnace.Read().isK2Closed == isSlow);
            }
        }

        TEST_CASE("Longer times in the settings allow for slower parts")
        {
            ControlConfig config;
            config.ssrSwitchTime = 100ms;
            config.contactorSettleTime = 600ms;
            Rig rig(config);
            rig.furnace.SetCondition(SimulatedCondition::SsrDelay, 70.0F);
            rig.furnace.SetCondition(SimulatedCondition::K1Delay, 400.0F);
            rig.Hold(200.0F);
            CHECK(rig.RunToFault(5min) == FaultCode::None);
        }

        TEST_CASE("The lid switch cuts K1's coil, and an open lid cools the furnace faster")
        {
            Rig rig;
            rig.Hold(400.0F);
            rig.TimeUntil([&rig] { return rig.furnace.GetKilnTemp() >= 399.0F; }, 1h);
            rig.furnace.SetLid(true);
            // The switch cuts the coil without the firmware, which isn't running here
            rig.furnace.Advance(100ms);
            rig.furnace.Advance(100ms);
            CHECK_FALSE(rig.furnace.Read().isK1Closed);
            const float open = rig.furnace.GetKilnTemp();
            rig.Run(1min);
            const float openLoss = open - rig.furnace.GetKilnTemp();
            CHECK(rig.Get().state == State::ManualPaused);

            REQUIRE(rig.Send(CommandId::Stop) == Result::Accepted);
            rig.furnace.SetLid(false);
            const float closed = rig.furnace.GetKilnTemp();
            rig.Run(1min);
            CHECK(openLoss > 5.0F * (closed - rig.furnace.GetKilnTemp()));
        }

        TEST_CASE("A lid switch that chatters or is disconnected pauses the heat, and ends the run after the limit")
        {
            for (const SimulatedFault fault : {SimulatedFault::LidSwitchChattering, SimulatedFault::LidSwitchDisconnected})
            {
                CAPTURE(static_cast<int>(fault));
                Rig rig;
                rig.Start(QUICK);
                REQUIRE(rig.RunUntil(State::ProfileRunning, 5s));
                rig.furnace.SetFault(fault, true);
                rig.Run(1s);
                CHECK(rig.Get().state == State::ProfilePaused);
                CHECK_FALSE(rig.furnace.Read().isK1Closed);
                CHECK(rig.RunUntil(State::ProfileStopped, 16min));
                CHECK(rig.Get().fault == FaultCode::None);
                rig.furnace.SetFault(fault, false);
                rig.Run(1min);
                CHECK(rig.Get().state == State::ProfileStopped);
            }
        }

        TEST_CASE("A lid contact that doesn't close K1's coil is found before heating")
        {
            Rig rig;
            rig.furnace.SetFault(SimulatedFault::LidContactsDisagree, true);
            rig.Start(QUICK);
            CHECK(rig.RunToFault(5s) == FaultCode::K1DidNotClose);
            CHECK(rig.furnace.GetKilnTemp() < 21.0F);
        }

        TEST_CASE("Closing the lid just before the limit carries on, and just after it doesn't")
        {
            for (const bool isManual : {false, true})
            {
                for (const bool isLate : {false, true})
                {
                    CAPTURE(isManual);
                    CAPTURE(isLate);
                    Rig rig;
                    if (isManual)
                    {
                        rig.Hold(100.0F);
                    }
                    else
                    {
                        rig.Start(QUICK);
                    }
                    const State running = isManual ? State::ManualHolding : State::ProfileRunning;
                    REQUIRE(rig.RunUntil(running, 5s));
                    rig.furnace.SetLid(true);
                    rig.Run(isLate ? Millis(15min + 1s) : Millis(15min - 5s));
                    rig.furnace.SetLid(false);
                    rig.Run(10s);
                    CHECK((rig.Get().state == running) == !isLate);
                    CHECK(rig.furnace.Read().isK1Closed == !isLate);
                }
            }
        }

        TEST_CASE("A furnace hotter than the start temperature cools to it, or to near the room's")
        {
            for (const float room : {5.0F, 40.0F})
            {
                CAPTURE(room);
                Rig rig;
                rig.furnace.SetCondition(SimulatedCondition::RoomTemp, room);
                rig.furnace.SetCondition(SimulatedCondition::HeatCapacity, 20.0F);
                rig.Hold(200.0F);
                rig.TimeUntil([&rig] { return rig.furnace.GetKilnTemp() >= 199.0F; }, 1h);
                Furnace::Profile profile = QUICK;
                profile.startTemp = 20.0F;
                REQUIRE(rig.Send(CommandId::Stop) == Result::Accepted);
                rig.Start(profile);
                rig.Run(1min);
                CHECK(rig.Get().isWaitingForTemperature);
                CHECK(rig.Get().power == 0.0F);
                // It would wait forever if it had to reach 20 in a room at 40
                CHECK(rig.TimeUntil([&rig] { return !rig.Get().isWaitingForTemperature; }, 6h) < 6h);
                CHECK(rig.RunUntil(State::ProfileCompleted, 1h));
            }
        }

        TEST_CASE("A hot furnace can start part way, where the profile matches it")
        {
            Rig rig;
            rig.Hold(140.0F);
            rig.TimeUntil([&rig] { return rig.furnace.GetKilnTemp() >= 139.0F; }, 1h);
            REQUIRE(rig.Send(CommandId::Stop) == Result::Accepted);
            REQUIRE(rig.Load(QUICK) == Result::Accepted);
            REQUIRE(rig.Send(CommandId::Jump, 0.0F, 660U) == Result::Accepted); // 140 on the second ramp
            REQUIRE(rig.Send(CommandId::Start) == Result::Accepted);
            REQUIRE(rig.RunUntil(State::ProfileRunning, 5s));
            CHECK_FALSE(rig.Get().isWaitingForTemperature);
            CHECK(rig.Get().targetTemp == doctest::Approx(140.0F).epsilon(0.01));
            CHECK(rig.TimeUntil([&rig] { return rig.Get().state == State::ProfileCompleted; }, 1h) < 4min);
        }

        TEST_CASE("A furnace too weak for its ramp makes the profile wait, and still finishes")
        {
            Rig strong;
            strong.Start(QUICK);
            REQUIRE(strong.RunUntil(State::ProfileCompleted, 1h));
            CHECK(strong.Get().place.waitTime < 1min);

            Rig weak;
            weak.furnace.SetCondition(SimulatedCondition::HeaterPower, 50.0F);
            weak.Start(QUICK);
            REQUIRE(weak.TimeUntil([&weak] { return weak.Get().isWaitingForTemperature; }, 10min) < 10min);
            REQUIRE(weak.RunUntil(State::ProfileCompleted, 2h));
            const RunPlace place = weak.Get().place;
            CHECK(place.waitTime > 2min);
            CHECK(std::chrono::abs(place.runTime - strong.Get().place.runTime - place.waitTime) < 1min);
        }

        TEST_CASE("ON is held for a moment, so pressing it right after clearing a fault closes K2")
        {
            Rig rig;
            rig.furnace.SetFault(SimulatedFault::StartButtonStuck, true);
            CHECK(rig.RunToFault(1s) == FaultCode::StartButtonStuck);
            rig.Run(1s);
            CHECK(!rig.Get().readings.isK2Closed);
            rig.furnace.SetFault(SimulatedFault::StartButtonStuck, false);

            SUBCASE("Before the controller lets K2 close")
            {
                rig.furnace.PressButton(true);
                CHECK(rig.Send(CommandId::ClearFault) == Result::Accepted);
                rig.Run(1s);
                CHECK(rig.Get().readings.isK2Closed);
            }

            SUBCASE("Long before the fault is cleared")
            {
                rig.furnace.PressButton(true);
                rig.Run(1s);
                CHECK(rig.Send(CommandId::ClearFault) == Result::Accepted);
                rig.Run(1s);
                CHECK(!rig.Get().readings.isK2Closed);
            }
        }

        TEST_CASE("Light and heavy furnaces both hold their temperature")
        {
            for (const float capacity : {30.0F, 100.0F, 400.0F})
            {
                CAPTURE(capacity);
                Rig rig;
                rig.furnace.SetCondition(SimulatedCondition::HeatCapacity, capacity);
                rig.Hold(600.0F);
                CHECK(rig.TimeUntil([&rig] { return rig.furnace.GetKilnTemp() >= 595.0F; }, 6h) < 6h);
                float highest = 0.0F;
                for (int i = 0; i < 60; ++i)
                {
                    rig.Run(1min);
                    highest = std::max(highest, rig.furnace.GetKilnTemp());
                }
                CHECK(highest < 625.0F);
                CHECK(rig.furnace.GetKilnTemp() == doctest::Approx(600.0F).epsilon(0.01));
                CHECK(rig.Get().fault == FaultCode::None);
            }
        }
    }
}
