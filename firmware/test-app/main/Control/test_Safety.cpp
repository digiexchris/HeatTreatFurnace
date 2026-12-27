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

        TEST_CASE("Two failures and then a pass don't trip, however often it happens")
        {
            ControlConfig config;
            const CurrentLimits limits = CurrentMeter(config).GetLimits();
            for (const bool isOn : {true, false})
            {
                SsrMonitor monitor(config);
                const float good = isOn ? 20.0F : 0.0F;
                const float bad = isOn ? 0.0F : 20.0F;
                const auto pulse = [&](float aCurrent)
                {
                    FaultCode fault = FaultCode::None;
                    for (int i = 0; i < 10; ++i)
                    {
                        const FaultCode found = monitor.Update(aCurrent, isOn, limits, 100ms);
                        fault = (found != FaultCode::None) ? found : fault;
                    }
                    for (int i = 0; i < 10; ++i)
                    {
                        const FaultCode found = monitor.Update(isOn ? 0.0F : 20.0F, !isOn, limits, 100ms);
                        fault = (found != FaultCode::None) ? found : fault;
                    }
                    return fault;
                };
                for (int i = 0; i < 5; ++i)
                {
                    CHECK(pulse(bad) == FaultCode::None);
                    CHECK(pulse(bad) == FaultCode::None);
                    CHECK(pulse(good) == FaultCode::None);
                }
                CHECK(monitor.GetFailureCount() == 10U);
                CHECK(pulse(bad) == FaultCode::None);
                CHECK(pulse(bad) == FaultCode::None);
                CHECK(pulse(bad) == (isOn ? FaultCode::NoHeatingCurrent : FaultCode::SsrStuckOn));
            }
        }

        TEST_CASE("Pulses too short to measure are skipped")
        {
            SsrMonitor monitor{ControlConfig{}};
            const CurrentLimits limits = CurrentMeter(ControlConfig{}).GetLimits();
            for (int i = 0; i < 100; ++i)
            {
                CHECK(monitor.Update(0.0F, true, limits, 100ms) == FaultCode::None);
                CHECK(monitor.Update(0.0F, true, limits, 100ms) == FaultCode::None);
                CHECK(monitor.Update(20.0F, false, limits, 100ms) == FaultCode::None);
            }
            CHECK(monitor.GetFailureCount() == 0U);
        }
    }

    TEST_SUITE("Contactor and current faults")
    {
        TEST_CASE("Too much current trips at once")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            fixture.furnace.elementCurrent = 80.0F;
            TimeToFault(fixture, 6s);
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
            CHECK(large.Get().fault == FaultCode::CurrentSensorZero);
            CHECK(large.Get().faultRecord.selfTestStep == 1U);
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
            CHECK(fixture.Get().readings.current == doctest::Approx(16.0F));
            CHECK(Calibrate(fixture, 200.0F) == Result::CalibrationImplausible);
            CHECK(Calibrate(fixture, NAN) == Result::CalibrationImplausible);
            CHECK_FALSE(fixture.Get().calibration.isCalibrated);
            CHECK(Calibrate(fixture, 20.0F) == Result::Accepted);
            fixture.Run(ControlFixture::CYCLE);
            CHECK(fixture.Get().readings.current == doctest::Approx(20.0F));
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
