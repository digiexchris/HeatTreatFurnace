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
        TEST_CASE("Progress covers the whole program, and survives a stop")
        {
            ControlFixture fixture;
            REQUIRE(fixture.Load(ControlFixture::TwoSegments()) == Result::Accepted);
            CHECK(fixture.Get().programElapsed == Millis{0});
            CHECK(fixture.Get().programLength == std::chrono::minutes(30));

            // Minute 17 is 2 minutes into the second segment, which starts at minute 15
            REQUIRE(fixture.Start(0U, 17U) == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ProfileRunning, std::chrono::seconds(10)));
            const Snapshot snapshot = fixture.Get();
            CHECK(snapshot.segment == 2U);
            CHECK(snapshot.programElapsed == std::chrono::minutes(15) + snapshot.segmentElapsed);
            CHECK(snapshot.programElapsed >= std::chrono::minutes(17));

            REQUIRE(fixture.Send(CommandId::Stop) == Result::Accepted);
            CHECK(fixture.Get().programElapsed >= snapshot.programElapsed);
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

        TEST_CASE("Start positions are 1-based segments and minutes from the start of the program")
        {
            ControlFixture fixture;
            fixture.Load(ControlFixture::TwoSegments());
            CHECK(fixture.Start(3U) == Result::InvalidPosition);
            CHECK(fixture.Start(0U, 30U) == Result::InvalidPosition);
            CHECK(fixture.Start(0U, 20U) == Result::Accepted);
            fixture.RunUntil(State::ProfileRunning, 5s);
            CHECK(fixture.Get().segment == 2U);
            CHECK(fixture.Get().segmentElapsed == Millis{5min});
            CHECK(fixture.Get().targetTemp == doctest::Approx(125.0F));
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
                fixture.Run(isReadError ? ControlFixture::CYCLE * fixture.config.sensorFaultLimit : ControlFixture::CYCLE);
                CHECK(fixture.Get().fault == item.expected);
            }
        }

        TEST_CASE("Power is capped while the kiln is cold")
        {
            HeatRegulator regulator(ControlConfig{}, ControlFixture::MakePid());
            CHECK(regulator.Update(800.0F, 249.0F, 100ms) == doctest::Approx(50.0F));
            CHECK(regulator.Update(800.0F, 250.0F, 100ms) == doctest::Approx(100.0F));
            CHECK(regulator.Update(240.0F, 220.0F, 100ms) <= 50.0F);
            CHECK(regulator.IsInBand());
            CHECK(regulator.Update(240.0F, 270.0F, 100ms) == doctest::Approx(0.0F));
            CHECK_FALSE(regulator.IsInBand());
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

        TEST_CASE("The SSR is on for the requested share of each window")
        {
            SsrModulator modulator(5s);
            int on = 0;
            for (int i = 0; i < 1000; ++i)
            {
                on += modulator.Update(30.0F, 100ms) ? 1 : 0;
            }
            CHECK(on == 300);
            CHECK_FALSE(modulator.Update(0.0F, 100ms));
        }

        TEST_CASE("Power that keeps dropping to zero doesn't switch the SSR more than once a window")
        {
            SsrModulator modulator(5s);
            int on = 0;
            int switches = 0;
            bool wasOn = false;
            for (int i = 0; i < 10000; ++i)
            {
                const bool isOn = modulator.Update((i % 2) == 0 ? 2.0F : 0.0F, 100ms);
                on += isOn ? 1 : 0;
                switches += (isOn && !wasOn) ? 1 : 0;
                wasOn = isOn;
            }
            CHECK(on <= 200);
            CHECK(switches <= 200);
        }

        TEST_CASE("Power too small for one cycle isn't rounded up or lost")
        {
            SsrModulator modulator(5s);
            int on = 0;
            for (int i = 0; i < 10000; ++i)
            {
                on += modulator.Update(0.5F, 100ms) ? 1 : 0;
            }
            CHECK(on == doctest::Approx(50).epsilon(0.1));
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
                        command.id = static_cast<CommandId>(1U << static_cast<unsigned>(1 + pick(8)));
                        command.targetTemp = static_cast<float>(pick(1300));
                        command.segment = static_cast<std::uint16_t>(pick(4));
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
                    fixture.furnace.readings.caseTemp = (pick(400) == 0) ? 200.0F : 20.0F;

                    fixture.loop.Cycle(ControlFixture::CYCLE);
                    const Snapshot snapshot = fixture.Get();
                    if (fixture.furnace.ssr)
                    {
                        const bool isTesting = snapshot.state == State::ProfileChecking || snapshot.state == State::ManualChecking;
                        CHECK((isTesting || snapshot.hasTarget));
                        CHECK(snapshot.fault == FaultCode::None);
                        heatedCycles += snapshot.hasTarget ? 1 : 0;
                    }
                    if (snapshot.fault != FaultCode::None)
                    {
                        CHECK(snapshot.state == State::Fault);
                        CHECK_FALSE(fixture.furnace.k1);
                        CHECK_FALSE(fixture.furnace.k2Hold);
                    }
                    fixture.furnace.Advance(ControlFixture::CYCLE);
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

        TEST_CASE("Current may take up to the settling time to stop")
        {
            for (const auto& [decay, expected] : {std::pair{200ms, State::ManualHolding}, std::pair{500ms, State::Fault}})
            {
                ControlConfig config;
                ControlFixture fixture(config);
                StartHold(fixture);
                REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
                fixture.Send(CommandId::Stop);
                fixture.Run(2s);
                // Decay follows a powered period, so test the reading at the end of a step directly
                PowerSelfTest test(config);
                Readings readings;
                Millis time{0};
                while (test.GetStep() != PowerSelfTest::Step::K1Blocks && test.GetStep() != PowerSelfTest::Step::Failed)
                {
                    readings.current = (time < decay) ? 20.0F : 0.0F;
                    test.Update(readings, test.GetRequest(), CurrentMeter(config).GetLimits(), 50ms);
                    time += 50ms;
                }
                CHECK((test.GetStep() == PowerSelfTest::Step::Failed) == (expected == State::Fault));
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
