#include <doctest/doctest.h>
#include "FakeFurnace.hpp"

#include <cmath>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;

    namespace
    {
        void Hold(ControlFixture& aFixture, float aTemp)
        {
            aFixture.Send(CommandId::SelectManual);
            REQUIRE(aFixture.SetTemp(aTemp) == Result::Accepted);
            REQUIRE(aFixture.RunUntil(State::ManualHolding, 5s));
        }

        Result Calibrate(ControlFixture& aFixture, float aCurrent)
        {
            Command command;
            command.id = CommandId::CalibrateCurrent;
            command.current = aCurrent;
            return aFixture.Send(command);
        }

        /// Time until a fault, or the limit
        Millis TimeToFault(ControlFixture& aFixture, Millis aLimit)
        {
            Millis time{0};
            while (time < aLimit && aFixture.Get().fault == FaultCode::None)
            {
                aFixture.Run(ControlFixture::CYCLE);
                time += ControlFixture::CYCLE;
            }
            return time;
        }

        void CheckAllOff(const ControlFixture& aFixture)
        {
            CHECK_FALSE(aFixture.furnace.ssr);
            CHECK_FALSE(aFixture.furnace.k1);
            CHECK_FALSE(aFixture.furnace.k2Hold);
        }
    }

    TEST_SUITE("Front panel buttons")
    {
        TEST_CASE("A button stuck since startup is a fault that can't be cleared until it's released")
        {
            struct Row
            {
                StuckButton button;
                FaultCode fault;
            };
            for (const Row& row : {Row{StuckButton::Start, FaultCode::StartButtonStuck}, Row{StuckButton::Stop, FaultCode::StopButtonStuck},
                                   Row{StuckButton::Knob, FaultCode::KnobStuck}})
            {
                ControlFixture fixture;
                Hold(fixture, 200.0F);
                fixture.furnace.readings.stuckButton = row.button;
                fixture.Run(200ms);
                CHECK(fixture.Get().state == State::Fault);
                CHECK(fixture.Get().fault == row.fault);
                CheckAllOff(fixture);

                fixture.Run(5s);
                CHECK(fixture.Send(CommandId::ClearFault) == Result::FaultCausePresent);
                fixture.furnace.readings.stuckButton = StuckButton::None;
                fixture.Run(200ms);
                CHECK(fixture.Send(CommandId::ClearFault) == Result::Accepted);
                CHECK(fixture.Get().state == State::Off);
            }
        }
    }

    TEST_SUITE("SSR checks while heating")
    {
        TEST_CASE("An SSR stuck on trips even though its on checks pass")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            fixture.furnace.ssrStuckOn = true;
            const Millis time = TimeToFault(fixture, 60s);
            CHECK(fixture.Get().fault == FaultCode::SsrStuckOn);
            CHECK(time > 10s);
            CHECK(time <= 16s);
            CheckAllOff(fixture);
        }

        TEST_CASE("An SSR stuck on trips at a steady 0%")
        {
            ControlFixture fixture;
            fixture.furnace.readings.kilnTemp = 300.0F;
            Hold(fixture, 100.0F);
            fixture.Run(20s);
            REQUIRE(fixture.Get().power == doctest::Approx(0.0F));
            REQUIRE(fixture.Get().fault == FaultCode::None);
            fixture.furnace.ssrStuckOn = true;
            CHECK(TimeToFault(fixture, 60s) <= 16s);
            CHECK(fixture.Get().fault == FaultCode::SsrStuckOn);
        }

        TEST_CASE("A failed element trips at part power and at a steady 100%")
        {
            for (const float start : {20.0F, 300.0F})
            {
                ControlFixture fixture;
                fixture.furnace.readings.kilnTemp = start;
                Hold(fixture, 900.0F);
                fixture.Run(20s);
                fixture.furnace.elementFailed = true;
                CHECK(TimeToFault(fixture, 60s) <= 21s);
                CHECK(fixture.Get().fault == FaultCode::NoHeatingCurrent);
            }
        }

        TEST_CASE("A failed element and a stuck SSR are found at every window length")
        {
            for (const Millis window : {1ms, 50ms, 100ms, 1000ms, 5000ms})
            {
                for (const bool isStuck : {false, true})
                {
                    CAPTURE(window.count());
                    CAPTURE(isStuck);
                    ControlConfig config;
                    config.ssrWindow = window;
                    ControlFixture fixture(config);
                    Hold(fixture, 200.0F); // At 50% power, being cold
                    fixture.Run(20s);
                    REQUIRE(fixture.Get().fault == FaultCode::None);
                    REQUIRE(fixture.Get().power == doctest::Approx(50.0F));
                    fixture.furnace.elementFailed = !isStuck;
                    fixture.furnace.ssrStuckOn = isStuck;
                    CHECK(TimeToFault(fixture, 60s) <= 17s);
                    CHECK(fixture.Get().fault == (isStuck ? FaultCode::SsrStuckOn : FaultCode::NoHeatingCurrent));
                }
            }
        }

        TEST_CASE("Two failures and then a pass don't trip, however often it happens")
        {
            const ControlConfig config;
            const CurrentLimits limits = CurrentMeter(config).GetLimits();
            for (const bool isOn : {true, false})
            {
                SsrMonitor monitor(config);
                SsrStatus status;
                status.onCurrent = 20.0F;
                CHECK(monitor.Update(status, limits, 100ms) == FaultCode::None);
                const auto check = [&](bool anIsGood)
                {
                    status.switches += 2U;
                    ++status.onChecks;
                    ++status.offChecks;
                    status.onCurrent = (isOn && !anIsGood) ? 0.0F : 20.0F;
                    status.offCurrent = (isOn || anIsGood) ? 0.0F : 20.0F;
                    return monitor.Update(status, limits, 1s);
                };
                for (int i = 0; i < 5; ++i)
                {
                    CHECK(check(false) == FaultCode::None);
                    CHECK(check(false) == FaultCode::None);
                    CHECK(check(true) == FaultCode::None);
                }
                CHECK(monitor.GetFailureCount() == 10U);
                CHECK(check(false) == FaultCode::None);
                CHECK(check(false) == FaultCode::None);
                CHECK(check(false) == (isOn ? FaultCode::NoHeatingCurrent : FaultCode::SsrStuckOn));
            }
        }

        TEST_CASE("Checks count once a second while switching, and every 5 seconds while not")
        {
            const CurrentLimits limits = CurrentMeter(ControlConfig{}).GetLimits();
            for (const auto& [switches, expected] : {std::pair{2U, 2s}, std::pair{0U, 10s}})
            {
                SsrMonitor monitor{ControlConfig{}};
                SsrStatus status; // No current while on
                CHECK(monitor.Update(status, limits, 100ms) == FaultCode::None);
                Millis time{0};
                FaultCode fault = FaultCode::None;
                while (fault == FaultCode::None && time < 60s)
                {
                    status.switches += switches;
                    ++status.onChecks;
                    fault = monitor.Update(status, limits, 100ms);
                    time += 100ms;
                }
                CHECK(fault == FaultCode::NoHeatingCurrent);
                CHECK(time == expected + 100ms);
            }
        }

        TEST_CASE("Measurements from before the heating began don't count")
        {
            SsrMonitor monitor{ControlConfig{}};
            const CurrentLimits limits = CurrentMeter(ControlConfig{}).GetLimits();
            SsrStatus status;
            for (int i = 0; i < 10; ++i)
            {
                ++status.onChecks;
                CHECK(monitor.Update(status, limits, 1s) == FaultCode::None);
                monitor.Reset();
            }
            CHECK(monitor.GetFailureCount() == 0U);
        }
    }

    TEST_SUITE("Element current and energy")
    {
        TEST_CASE("The current shown is steady while the SSR switches, and live once stopped")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            for (int i = 0; i < 300; ++i)
            {
                fixture.Run(ControlFixture::CYCLE);
                CHECK(fixture.Get().elementCurrent == doctest::Approx(20.0F));
            }
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            CHECK(fixture.Get().elementCurrent == doctest::Approx(0.0F));
        }

        TEST_CASE("Energy counts the time on, at every window length")
        {
            for (const Millis window : {50ms, 100ms, 5000ms})
            {
                ControlConfig config;
                config.ssrWindow = window;
                ControlFixture fixture(config);
                Hold(fixture, 200.0F);
                const double before = fixture.Get().totals.charge;
                fixture.Run(100s);
                CHECK(fixture.Get().totals.charge - before == doctest::Approx(20.0 * 50.0).epsilon(0.03));
            }
        }

        TEST_CASE("Reports cover whole windows, and at least a second")
        {
            for (const auto& [window, time] : {std::pair{100ms, 1000ms}, std::pair{5000ms, 5000ms}})
            {
                ControlConfig config;
                config.ssrWindow = window;
                ControlFixture fixture(config);
                CHECK(fixture.Get().ssrReport.number == 0U);
                Hold(fixture, 200.0F);
                fixture.Run(60s);
                const SsrReport report = fixture.Get().ssrReport;
                CHECK(report.number >= static_cast<std::uint32_t>(60s / time) - 6U);
                CHECK(report.time.count() == doctest::Approx(std::chrono::duration_cast<Micros>(time).count()).epsilon(0.11));
                CHECK(report.onTime.count() == doctest::Approx(report.time.count() / 2.0).epsilon(0.1));
                CHECK(report.current == doctest::Approx(20.0F));
            }
        }

        TEST_CASE("Too much current is noticed on the first short pulse")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            fixture.Run(1s);
            fixture.furnace.elementCurrent = 80.0F;
            CHECK(TimeToFault(fixture, 6s) <= 300ms);
            CHECK(fixture.Get().fault == FaultCode::CurrentTooHigh);
            CHECK(fixture.Get().faultRecord.readings.current == doctest::Approx(80.0F));
        }
    }

    TEST_SUITE("Contactor and current faults")
    {
        TEST_CASE("Too much current trips at once")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            fixture.furnace.elementCurrent = 80.0F;
            CHECK(TimeToFault(fixture, 6s) <= 300ms);
            CHECK(fixture.Get().fault == FaultCode::CurrentTooHigh);
            CheckAllOff(fixture);
        }

        TEST_CASE("K1 dropping out during heating trips")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            fixture.furnace.k1StuckOpen = true;
            CHECK(TimeToFault(fixture, 5s) <= 600ms);
            CHECK(fixture.Get().fault == FaultCode::K1DidNotClose);
        }

        TEST_CASE("K1 staying closed after Stop trips K2")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            fixture.furnace.k1Welded = true;
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            CHECK(fixture.Get().fault == FaultCode::K1DidNotOpen);
            CHECK_FALSE(fixture.furnace.readings.isK2Closed);
        }

        TEST_CASE("Current while K1 is open trips in any mode")
        {
            ControlFixture fixture;
            fixture.furnace.sensorOffset = 20.0F;
            fixture.Run(1s);
            CHECK(fixture.Get().fault == FaultCode::K1NotBlocking);
        }

        TEST_CASE("K2 staying closed is reported after the first fault, and blocks clearing it")
        {
            ControlFixture fixture;
            fixture.furnace.k2Welded = true;
            fixture.furnace.readings.caseTemp = 90.0F;
            fixture.Run(1s);
            CHECK(fixture.Get().fault == FaultCode::CaseTooHot);
            CHECK(fixture.Get().followingFault == FaultCode::K2DidNotOpen);

            fixture.furnace.readings.caseTemp = 20.0F;
            CHECK(fixture.Send(CommandId::ClearFault) == Result::FaultCausePresent);
            fixture.furnace.k2Welded = false;
            fixture.Run(ControlFixture::CYCLE);
            CHECK(fixture.Send(CommandId::ClearFault) == Result::Accepted);
            CHECK(fixture.Get().followingFault == FaultCode::None);
        }

        TEST_CASE("K2 found closed at startup is a fault unless it opens")
        {
            for (const bool isWelded : {true, false})
            {
                FakeFurnace furnace;
                furnace.readings.isK2Closed = true;
                furnace.k2Welded = isWelded;
                Mailbox mailbox;
                ControlLoop loop(furnace, mailbox, ControlConfig{}, ControlFixture::MakePid());
                loop.Cycle(100ms);
                CHECK_FALSE(furnace.k2Hold);
                for (int i = 0; i < 10; ++i)
                {
                    loop.Cycle(100ms);
                }
                CHECK(mailbox.GetSnapshot().fault == (isWelded ? FaultCode::K2DidNotOpen : FaultCode::None));
                CHECK(furnace.k2Hold == !isWelded);
            }
        }

        TEST_CASE("Occasional bad temperature readings are tolerated, a run of them isn't")
        {
            ControlFixture fixture;
            for (int i = 0; i < 20; ++i)
            {
                // 4 bad readings in every 10 seconds
                for (int bad = 0; bad < 4; ++bad)
                {
                    fixture.furnace.readings.isKilnValid = false;
                    fixture.Run(ControlFixture::CYCLE);
                    fixture.furnace.readings.isKilnValid = true;
                    fixture.Run(ControlFixture::CYCLE);
                }
                CHECK(fixture.Get().fault == FaultCode::None);
                fixture.Run(10s);
            }
            for (int bad = 0; bad < 5; ++bad)
            {
                fixture.furnace.readings.isKilnValid = false;
                fixture.Run(ControlFixture::CYCLE);
                fixture.furnace.readings.isKilnValid = true;
                fixture.Run(1s);
            }
            CHECK(fixture.Get().fault == FaultCode::KilnThermocouple);
        }
    }

    TEST_SUITE("No-rise check")
    {
        TEST_CASE("Heating with no rise trips after 15 minutes at full power, 30 at half")
        {
            for (const auto& [start, expected] : {std::pair{300.0F, 15min}, std::pair{20.0F, 30min}})
            {
                ControlFixture fixture;
                fixture.furnace.readings.kilnTemp = start;
                fixture.furnace.isThermocoupleOut = true;
                Hold(fixture, 900.0F);
                const Millis time = TimeToFault(fixture, 40min);
                CHECK(fixture.Get().fault == FaultCode::KilnNotHeating);
                CHECK(time > expected - 1min);
                CHECK(time < expected + 1min);
                CheckAllOff(fixture);
            }
        }

        TEST_CASE("It also trips when the target is close enough for the PID")
        {
            ControlFixture fixture;
            fixture.furnace.isThermocoupleOut = true;
            Hold(fixture, 40.0F);
            CHECK(TimeToFault(fixture, 40min) < 35min);
            CHECK(fixture.Get().fault == FaultCode::KilnNotHeating);
        }

        TEST_CASE("Slow heating, holding, cooling, and a disabled check don't trip")
        {
            ControlFixture slow;
            slow.furnace.heatRate = 0.03F;
            Hold(slow, 200.0F);
            CHECK(TimeToFault(slow, 1h) == 1h);

            ControlFixture hold;
            Hold(hold, 100.0F);
            CHECK(TimeToFault(hold, 2h) == 2h);

            ControlFixture cooling;
            cooling.furnace.readings.kilnTemp = 500.0F;
            Hold(cooling, 100.0F);
            CHECK(TimeToFault(cooling, 1h) == 1h);

            ControlConfig config;
            config.noRiseTime = 0ms;
            ControlFixture disabled(config);
            disabled.furnace.isThermocoupleOut = true;
            Hold(disabled, 900.0F);
            CHECK(TimeToFault(disabled, 1h) == 1h);
        }
    }

    TEST_SUITE("Current calibration")
    {
        TEST_CASE("The self-test removes a small zero offset, and rejects a large one")
        {
            ControlFixture small;
            small.furnace.sensorOffset = 1.5F;
            Hold(small, 200.0F);
            CHECK(TimeToFault(small, 60s) == 60s);
            CHECK(small.Get().calibration.zero == doctest::Approx(1.5F));

            ControlFixture large;
            large.furnace.sensorOffset = 3.0F;
            large.Send(CommandId::SelectManual);
            REQUIRE(large.SetTemp(200.0F) == Result::Accepted);
            CHECK(large.RunUntil(State::Fault, 5s));
            CHECK(large.Get().fault == FaultCode::CurrentSensor);
            CHECK(large.Get().faultRecord.selfTestStep == 1U);
        }

        TEST_CASE("A current sensor without a good signal is a fault in any mode, and blocks clearing it")
        {
            for (const bool isHeating : {false, true})
            {
                ControlFixture fixture;
                if (isHeating)
                {
                    Hold(fixture, 200.0F);
                }
                fixture.furnace.readings.isCurrentValid = false;
                fixture.Run(100ms);
                CHECK(fixture.Get().fault == FaultCode::CurrentSensor);
                fixture.Run(1s);
                CHECK(fixture.Send(CommandId::ClearFault) == Result::FaultCausePresent);
                fixture.furnace.readings.isCurrentValid = true;
                fixture.Run(1s);
                CHECK(fixture.Send(CommandId::ClearFault) == Result::Accepted);
            }
        }

        TEST_CASE("A clamp meter reading corrects the amps")
        {
            ControlFixture fixture;
            fixture.furnace.sensorGain = 0.8F;
            fixture.furnace.sensorOffset = 1.0F;
            fixture.furnace.readings.kilnTemp = 300.0F;
            CHECK(Calibrate(fixture, 20.0F) == Result::NotAllowedNow);
            Hold(fixture, 900.0F);
            CHECK(Calibrate(fixture, 20.0F) == Result::CalibrationNotReady);
            fixture.Run(10s);
            CHECK(fixture.Get().elementCurrent == doctest::Approx(16.0F));
            CHECK(Calibrate(fixture, 200.0F) == Result::CalibrationImplausible);
            CHECK(Calibrate(fixture, NAN) == Result::CalibrationImplausible);
            CHECK_FALSE(fixture.Get().calibration.isCalibrated);
            CHECK(Calibrate(fixture, 20.0F) == Result::Accepted);
            fixture.Run(1s);
            CHECK(fixture.Get().elementCurrent == doctest::Approx(20.0F));
            CHECK(fixture.Get().calibration.isCalibrated);
        }

        TEST_CASE("Once calibrated, losing part of the elements is noticed")
        {
            for (const bool isCalibrated : {false, true})
            {
                ControlFixture fixture;
                fixture.furnace.readings.kilnTemp = 300.0F;
                Hold(fixture, 900.0F);
                fixture.Run(10s);
                if (isCalibrated)
                {
                    REQUIRE(Calibrate(fixture, 20.0F) == Result::Accepted);
                }
                fixture.furnace.elementCurrent = 10.0F;
                TimeToFault(fixture, 60s);
                CHECK(fixture.Get().fault == (isCalibrated ? FaultCode::NoHeatingCurrent : FaultCode::None));
            }
        }
    }
}
