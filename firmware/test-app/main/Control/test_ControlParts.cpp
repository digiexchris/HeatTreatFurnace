#include <doctest/doctest.h>
#include "FakeFurnace.hpp"
#include "Control/FaultCounter.hpp"
#include "Control/RiseMonitor.hpp"
#include "Control/SafetyMonitor.hpp"

#include <cmath>
#include <initializer_list>
#include <limits>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using doctest::Approx;

    namespace
    {
        Readings GoodReadings()
        {
            Readings readings;
            readings.kilnTemp = 100.0F;
            readings.caseTemp = 30.0F;
            readings.isKilnValid = true;
            readings.isCaseValid = true;
            return readings;
        }

        CurrentLimits Limits()
        {
            return CurrentMeter(ControlConfig{}).GetLimits();
        }
    }

    TEST_SUITE("Safety limits")
    {
        TEST_CASE("Each limit itself is allowed, and anything past it is a fault")
        {
            struct Case
            {
                void (*set)(Readings&, PowerRequest&);
                Millis time;
                FaultCode expected;
            };
            const Case cases[] = {
                {[](Readings& r, PowerRequest&) { r.kilnAge = 2000ms; }, 0ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.kilnAge = 2001ms; }, 0ms, FaultCode::KilnReadingStale},
                {[](Readings& r, PowerRequest&) { r.kilnTemp = 1200.0F; }, 0ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.kilnTemp = 1200.1F; }, 0ms, FaultCode::KilnTooHot},
                {[](Readings& r, PowerRequest&) { r.kilnTemp = -10.0F; }, 0ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.kilnTemp = -10.1F; }, 0ms, FaultCode::KilnTooCold},
                {[](Readings& r, PowerRequest&) { r.caseAge = 2000ms; }, 0ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.caseAge = 2001ms; }, 0ms, FaultCode::CaseReadingStale},
                {[](Readings& r, PowerRequest&) { r.caseTemp = 70.0F; }, 0ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.caseTemp = 70.1F; }, 0ms, FaultCode::CaseTooHot},
                {[](Readings& r, PowerRequest&) { r.peakCurrent = 60.0F; }, 0ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.peakCurrent = 60.1F; }, 0ms, FaultCode::CurrentTooHigh},
                // 250 for K1, 20 for the SSR, and 40 to measure
                {[](Readings& r, PowerRequest&) { r.current = 5.0F; }, 310ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.current = 5.0F; }, 311ms, FaultCode::K1NotBlocking},
                {[](Readings& r, PowerRequest&) { r.current = 4.9F; }, 311ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.isK2Closed = true; }, 250ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.isK2Closed = true; }, 251ms, FaultCode::K2DidNotOpen},
                {[](Readings&, PowerRequest& o) { o.closeK1 = true; }, 250ms, FaultCode::None},
                {[](Readings&, PowerRequest& o) { o.closeK1 = true; }, 251ms, FaultCode::K1DidNotClose},
                {[](Readings& r, PowerRequest&) { r.isK1Closed = true; }, 250ms, FaultCode::None},
                {[](Readings& r, PowerRequest&) { r.isK1Closed = true; }, 251ms, FaultCode::K1DidNotOpen}};
            int number = 0;
            for (const Case& item : cases)
            {
                CAPTURE(number++);
                SafetyMonitor monitor(ControlConfig{});
                Readings readings = GoodReadings();
                PowerRequest outputs;
                item.set(readings, outputs);
                monitor.Update(readings, outputs, Limits(), item.time);
                CHECK(monitor.GetFault() == item.expected);
            }
        }

        TEST_CASE("Clearing a fault names what is still wrong")
        {
            struct Case
            {
                void (*set)(Readings&);
                FaultCode expected;
            };
            const Case cases[] = {
                {[](Readings&) {}, FaultCode::None},
                {[](Readings& r) { r.isKilnValid = false; }, FaultCode::KilnThermocouple},
                {[](Readings& r) { r.isCaseValid = false; }, FaultCode::CaseThermocouple},
                {[](Readings& r) { r.caseTemp = 71.0F; }, FaultCode::CaseTooHot},
                {[](Readings& r) { r.current = 4.9F; }, FaultCode::None},
                {[](Readings& r) { r.current = 5.0F; }, FaultCode::SsrStuckOn},
                {[](Readings& r) { r.isK1Closed = true; }, FaultCode::K1DidNotOpen},
                {[](Readings& r) { r.isK2Closed = true; }, FaultCode::K2DidNotOpen},
                {[](Readings& r) { r.stuckButton = StuckButton::Knob; }, FaultCode::KnobStuck}};
            for (const Case& item : cases)
            {
                SafetyMonitor monitor(ControlConfig{});
                monitor.Trip(FaultCode::KilnNotHeating);
                Readings readings = GoodReadings();
                item.set(readings);
                CHECK(monitor.TryClear(readings) == item.expected);
                CHECK(monitor.HasFault() == (item.expected != FaultCode::None));
            }
        }

        TEST_CASE("Clearing a thermocouple fault starts the count of bad readings again")
        {
            for (const bool isKiln : {true, false})
            {
                SafetyMonitor monitor(ControlConfig{});
                Readings bad = GoodReadings();
                (isKiln ? bad.isKilnValid : bad.isCaseValid) = false;
                const auto update = [&](int aCount)
                {
                    for (int i = 0; i < aCount; ++i)
                    {
                        monitor.Update(bad, PowerRequest{}, Limits(), 100ms);
                    }
                };
                update(5);
                CHECK(monitor.GetFault() == (isKiln ? FaultCode::KilnThermocouple : FaultCode::CaseThermocouple));
                REQUIRE(monitor.TryClear(GoodReadings()) == FaultCode::None);
                update(4);
                CHECK_FALSE(monitor.HasFault());
                update(1);
                CHECK(monitor.HasFault());
            }
        }

        TEST_CASE("The number of bad readings and their time limit are both exact")
        {
            FaultCounter counter(3U, 1000ms);
            CHECK_FALSE(counter.Update(true, 100ms));
            CHECK_FALSE(counter.Update(true, 500ms));
            CHECK(counter.Update(true, 500ms));

            FaultCounter slow(3U, 1000ms);
            CHECK_FALSE(slow.Update(true, 100ms));
            CHECK_FALSE(slow.Update(true, 500ms));
            CHECK_FALSE(slow.Update(true, 501ms));

            CHECK(FaultCounter(0U, 1000ms).Update(true, 100ms));
        }
    }

    TEST_SUITE("Power self-test steps")
    {
        using Step = PowerSelfTest::Step;

        Readings Working(const PowerSelfTest& aTest)
        {
            Readings readings = GoodReadings();
            readings.isK1Closed = aTest.GetRequest().closeK1;
            readings.current = aTest.GetStep() == Step::Heats ? 20.0F : 0.0F;
            return readings;
        }

        TEST_CASE("Each step finds its own fault, and allows its own limit")
        {
            struct Case
            {
                Step step;
                float current;
                bool isK1Closed;
                FaultCode expected;
            };
            const Case cases[] = {
                {Step::AllOff, 4.9F, false, FaultCode::None},
                {Step::AllOff, 5.0F, false, FaultCode::K1NotBlocking},
                {Step::AllOff, 0.0F, true, FaultCode::K1DidNotOpen},
                {Step::K1Blocks, 0.5F, false, FaultCode::None},
                {Step::K1Blocks, 0.6F, false, FaultCode::K1NotBlocking},
                {Step::SsrBlocks, 0.5F, true, FaultCode::None},
                {Step::SsrBlocks, 0.6F, true, FaultCode::SsrStuckOn},
                {Step::SsrBlocks, 0.0F, false, FaultCode::K1DidNotClose},
                {Step::Heats, 5.0F, true, FaultCode::None},
                {Step::Heats, 4.9F, true, FaultCode::NoHeatingCurrent},
                {Step::Heats, 60.0F, true, FaultCode::None},
                {Step::Heats, 60.1F, true, FaultCode::CurrentTooHigh}};
            for (const Case& item : cases)
            {
                CAPTURE(PowerSelfTest::GetNumber(item.step));
                CAPTURE(item.current);
                PowerSelfTest test(ControlConfig{});
                Step last = Step::Idle;
                for (int i = 0; i < 200 && test.GetStep() != Step::Passed && test.GetStep() != Step::Failed; ++i)
                {
                    Readings readings = Working(test);
                    last = test.GetStep();
                    if (last == item.step)
                    {
                        readings.current = item.current;
                        readings.isK1Closed = item.isK1Closed;
                    }
                    test.Update(readings, test.GetRequest(), Limits(), 10ms);
                }
                const bool isGood = item.expected == FaultCode::None;
                CHECK(test.GetStep() == (isGood ? Step::Passed : Step::Failed));
                CHECK(last == (isGood ? Step::Heats : item.step));
                CHECK(test.GetFault() == item.expected);
                // Heat is only wanted once everything has passed
                CHECK(test.GetRequest().closeK1 == isGood);
                CHECK(test.GetRequest().ssr.mode == SsrMode::Off);

                const Step result = test.GetStep();
                test.Update(GoodReadings(), test.GetRequest(), Limits(), 10s);
                CHECK(test.GetStep() == result);
                test.Reset();
                CHECK(test.GetStep() == Step::Idle);
                CHECK(test.GetFault() == FaultCode::None);
            }
        }

        TEST_CASE("Every step waits for its parts to settle before it checks them")
        {
            PowerSelfTest test(ControlConfig{});
            test.Update(Working(test), test.GetRequest(), Limits(), 10ms);
            for (const auto& item : {std::pair{Step::AllOff, 25}, std::pair{Step::K1Blocks, 6}, std::pair{Step::SsrOffBeforeK1, 6},
                                     std::pair{Step::SsrBlocks, 25}, std::pair{Step::Heats, 6}})
            {
                const Step step = item.first;
                CAPTURE(PowerSelfTest::GetNumber(step));
                int updates = 0;
                while (test.GetStep() == step && updates < 100)
                {
                    test.Update(Working(test), test.GetRequest(), Limits(), 10ms);
                    ++updates;
                }
                CHECK(updates == item.second);
            }
            CHECK(test.GetStep() == Step::Passed);
        }

        TEST_CASE("Steps are numbered as in the design document")
        {
            CHECK(PowerSelfTest::GetNumber(Step::Idle) == 0U);
            CHECK(PowerSelfTest::GetNumber(Step::AllOff) == 1U);
            CHECK(PowerSelfTest::GetNumber(Step::K1Blocks) == 2U);
            CHECK(PowerSelfTest::GetNumber(Step::SsrOffBeforeK1) == 2U);
            CHECK(PowerSelfTest::GetNumber(Step::SsrBlocks) == 3U);
            CHECK(PowerSelfTest::GetNumber(Step::Heats) == 4U);
            CHECK(PowerSelfTest::GetNumber(Step::Passed) == 0U);
            CHECK(PowerSelfTest::GetNumber(Step::Failed) == 0U);
        }
    }

    TEST_SUITE("Current meter")
    {
        TEST_CASE("Calibrating averages the latest readings, and starts again after a reset")
        {
            CurrentMeter meter(ControlConfig{});
            for (const float reading : {10.0F, 20.0F, 30.0F, 20.0F})
            {
                meter.Track(reading);
            }
            CHECK(meter.Calibrate(20.0F) == Result::CalibrationNotReady);
            meter.Track(20.0F);
            CHECK(meter.GetFactor() == 0.0F);
            REQUIRE(meter.Calibrate(30.0F) == Result::Accepted);
            CHECK(meter.GetFactor() == Approx(1.5F));
            CHECK(meter.ToAmps(10.0F) == Approx(15.0F));

            meter.ResetAverage();
            CHECK(meter.Calibrate(30.0F) == Result::CalibrationNotReady);
            for (int i = 0; i < 5; ++i)
            {
                meter.Track(40.0F);
            }
            REQUIRE(meter.Calibrate(40.0F) == Result::Accepted);
            CHECK(meter.GetFactor() == Approx(1.0F));
        }

        TEST_CASE("One reading is enough if that's the setting")
        {
            ControlConfig config;
            CurrentMeter meter(config);
            config.minCalibrationReadings = 0U;
            meter.SetConfig(config);
            CHECK(meter.Calibrate(20.0F) == Result::CalibrationNotReady);
            meter.Track(10.0F);
            meter.Track(20.0F);
            REQUIRE(meter.Calibrate(20.0F) == Result::Accepted);
            CHECK(meter.GetFactor() == Approx(1.0F));
        }

        TEST_CASE("Calibration limits are exact")
        {
            struct Case
            {
                float reading;
                float actual;
                Result expected;
            };
            for (const Case& item : {Case{20.0F, 10.0F, Result::Accepted}, Case{20.0F, 9.9F, Result::CalibrationImplausible},
                                     Case{20.0F, 40.0F, Result::Accepted}, Case{20.0F, 40.1F, Result::CalibrationImplausible},
                                     Case{0.5F, 0.5F, Result::Accepted}, Case{0.0F, 20.0F, Result::CalibrationNotReady},
                                     Case{-5.0F, 20.0F, Result::CalibrationNotReady}, Case{NAN, 20.0F, Result::CalibrationNotReady}})
            {
                CAPTURE(item.reading);
                CAPTURE(item.actual);
                CurrentMeter meter(ControlConfig{});
                for (int i = 0; i < 5; ++i)
                {
                    meter.Track(item.reading);
                }
                CHECK(meter.Calibrate(item.actual) == item.expected);
            }
        }

        TEST_CASE("A saved calibration at its limits is kept, and one past them isn't")
        {
            const ControlConfig config;
            const auto isValid = [&config](float aZero, float aFactor, float aNormal)
            {
                return CurrentMeter::IsValid(Calibration{aZero, aFactor, aNormal, true}, config);
            };
            CHECK(isValid(2.0F, 0.5F, 0.0F));
            CHECK(isValid(-2.0F, 2.0F, 20.0F));
            CHECK_FALSE(isValid(2.1F, 1.0F, 20.0F));
            CHECK_FALSE(isValid(0.0F, 0.49F, 20.0F));
            CHECK_FALSE(isValid(0.0F, 2.01F, 20.0F));
            CHECK_FALSE(isValid(0.0F, 1.0F, -1.0F));

            CurrentMeter meter(config);
            CHECK(meter.TrySetZero(2.0F));
            CHECK(meter.GetCalibration().zero == 2.0F);
            CHECK_FALSE(meter.TrySetZero(-2.1F));
            CHECK(meter.GetCalibration().zero == 2.0F);
        }

        TEST_CASE("The limits are the settings until it's calibrated, then 30% either way")
        {
            CurrentMeter meter(ControlConfig{});
            const CurrentLimits before = meter.GetLimits(20.0F);
            CHECK(before.maxOff == Approx(0.5F));
            CHECK(before.minOn == Approx(5.0F));
            CHECK(before.maxOn == Approx(60.0F));

            meter.SetCalibration(Calibration{0.0F, 1.0F, 20.0F, true});
            const CurrentLimits after = meter.GetLimits();
            CHECK(after.maxOff == Approx(0.5F));
            CHECK(after.minOn == Approx(14.0F));
            CHECK(after.maxOn == Approx(26.0F));
            CHECK(meter.GetLimits(10.0F).maxOn == Approx(13.0F));
        }
    }

    TEST_SUITE("Heat regulator")
    {
        TEST_CASE("The band's edge is inside it, and there is no power above the target")
        {
            HeatRegulator regulator(ControlConfig{}, ControlFixture::MakePid());
            (void)regulator.Update(800.0F, 775.0F, 100ms);
            CHECK(regulator.IsInBand());
            CHECK(regulator.Update(800.0F, 810.0F, 100ms) == 0.0F);
            CHECK(regulator.IsInBand());
        }

        TEST_CASE("Leaving the band or resetting forgets what the PID had built up")
        {
            for (const bool isReset : {true, false})
            {
                HeatRegulator regulator(ControlConfig{}, ControlFixture::MakePid());
                const float fresh = regulator.Update(800.0F, 798.0F, 100ms);
                float power = fresh;
                for (int i = 0; i < 1000; ++i)
                {
                    power = regulator.Update(800.0F, 798.0F, 100ms);
                }
                CHECK(power > fresh + 30.0F);
                if (isReset)
                {
                    regulator.Reset();
                    CHECK_FALSE(regulator.IsInBand());
                }
                else
                {
                    CHECK(regulator.Update(800.0F, 700.0F, 100ms) == Approx(100.0F));
                }
                CHECK(regulator.Update(800.0F, 798.0F, 100ms) == Approx(fresh));
            }
        }
    }

    TEST_SUITE("Rise monitor")
    {
        TEST_CASE("The time limit is exact at full power")
        {
            RiseMonitor monitor(ControlConfig{});
            CHECK_FALSE(monitor.Update(500.0F, 100.0F, 100.0F, 15min - 1ms));
            CHECK(monitor.Update(500.0F, 100.0F, 100.0F, 1ms));
        }

        TEST_CASE("A rise of 5 degrees starts the time again")
        {
            RiseMonitor monitor(ControlConfig{});
            CHECK_FALSE(monitor.Update(500.0F, 100.0F, 100.0F, 14min));
            CHECK_FALSE(monitor.Update(500.0F, 105.0F, 100.0F, 1min));
            CHECK_FALSE(monitor.Update(500.0F, 105.0F, 100.0F, 15min - 1ms));
            CHECK(monitor.Update(500.0F, 105.0F, 100.0F, 1ms));
        }

        TEST_CASE("It only expects a rise while the target is more than 5 degrees away")
        {
            RiseMonitor monitor(ControlConfig{});
            CHECK_FALSE(monitor.Update(105.0F, 100.0F, 100.0F, 1h));
            CHECK_FALSE(monitor.Update(std::nullopt, 100.0F, 100.0F, 1h));
            CHECK(monitor.Update(105.1F, 100.0F, 100.0F, 1h));
        }

        TEST_CASE("Where an earlier run started doesn't count as a rise in the next one")
        {
            RiseMonitor monitor(ControlConfig{});
            CHECK_FALSE(monitor.Update(500.0F, 100.0F, 100.0F, 1min));
            CHECK_FALSE(monitor.Update(std::nullopt, 110.0F, 0.0F, 1min));
            CHECK(monitor.Update(500.0F, 110.0F, 100.0F, 15min));
        }
    }

    TEST_SUITE("SSR monitor")
    {
        SsrStatus Status(std::uint32_t anOnChecks, std::uint32_t anOffChecks, std::uint32_t aSwitches)
        {
            SsrStatus status;
            status.onChecks = anOnChecks;
            status.offChecks = anOffChecks;
            status.switches = aSwitches;
            status.onCurrent = 20.0F;
            return status;
        }

        TEST_CASE("The first new check of each kind counts at once, and the limits themselves pass")
        {
            struct Case
            {
                float onCurrent;
                float offCurrent;
                FaultCode expected;
            };
            for (const Case& item : {Case{5.0F, 0.5F, FaultCode::None}, Case{4.9F, 0.0F, FaultCode::NoHeatingCurrent},
                                     Case{20.0F, 0.6F, FaultCode::SsrStuckOn}})
            {
                ControlConfig config;
                SsrMonitor monitor(config);
                config.ssrCheckFailLimit = 1U;
                monitor.SetConfig(config);

                SsrStatus status = Status(5U, 5U, 7U);
                status.onCurrent = item.onCurrent;
                status.offCurrent = item.offCurrent;
                CHECK(monitor.Update(status, Limits(), 100ms) == FaultCode::None);
                status.onChecks = 6U;
                status.offChecks = 6U;
                CHECK(monitor.Update(status, Limits(), 100ms) == item.expected);
            }
        }

        TEST_CASE("Once the SSR stops switching, checks count every 5 seconds again")
        {
            SsrMonitor monitor(ControlConfig{});
            SsrStatus status = Status(0U, 0U, 0U);
            status.onCurrent = 0.0F;
            (void)monitor.Update(status, Limits(), 100ms);
            status.switches = 1U;
            status.onChecks = 1U;
            (void)monitor.Update(status, Limits(), 100ms);
            CHECK(monitor.GetFailureCount() == 1U);
            for (std::uint32_t check = 2U; check < 6U; ++check)
            {
                status.onChecks = check;
                (void)monitor.Update(status, Limits(), 1s);
                CHECK(monitor.GetFailureCount() == 1U);
            }
            status.onChecks = 6U;
            (void)monitor.Update(status, Limits(), 1s);
            CHECK(monitor.GetFailureCount() == 2U);
        }
    }

    TEST_SUITE("Mailbox")
    {
        TEST_CASE("Only one profile and one set of settings can wait at a time")
        {
            Mailbox mailbox;
            CHECK(mailbox.SubmitLoad(1U, ControlFixture::TwoSegments()));
            CHECK_FALSE(mailbox.SubmitLoad(2U, ControlFixture::TwoSegments()));
            CHECK(mailbox.SubmitSettings(3U, ControlSettings{}, std::nullopt));
            CHECK_FALSE(mailbox.SubmitSettings(4U, ControlSettings{}, std::nullopt));

            Command command;
            Furnace::Profile profile;
            REQUIRE(mailbox.TakeCommand(command, profile));
            CHECK(command.ticket == 1U);
            CHECK(profile.segments.size() == 2U);
            REQUIRE(mailbox.TakeCommand(command, profile));
            CHECK(command.ticket == 3U);
            (void)mailbox.TakeSettings();
            CHECK_FALSE(mailbox.TakeCommand(command, profile));
            CHECK(mailbox.SubmitLoad(5U, ControlFixture::TwoSegments()));
            CHECK(mailbox.SubmitSettings(6U, ControlSettings{}, std::nullopt));
        }

        TEST_CASE("Loading and configuring need their contents")
        {
            Mailbox mailbox;
            for (const CommandId id : {CommandId::Load, CommandId::Configure})
            {
                Command command;
                command.id = id;
                CHECK_FALSE(mailbox.Submit(command));
                Furnace::Profile profile;
                CHECK_FALSE(mailbox.TakeCommand(command, profile));
            }
        }
    }
}
