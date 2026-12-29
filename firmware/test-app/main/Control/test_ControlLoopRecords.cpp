#include <doctest/doctest.h>
#include "FakeFurnace.hpp"

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using doctest::Approx;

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

        ControlSettings Settings()
        {
            ControlSettings settings;
            settings.pid = ControlFixture::MakePid();
            return settings;
        }

        /// Stops at the first cycle that shows the fault
        void RunToFault(ControlFixture& aFixture, Millis aLimit)
        {
            REQUIRE(aFixture.RunUntil(State::Fault, aLimit));
        }
    }

    TEST_SUITE("Fault record")
    {
        TEST_CASE("It's complete in the same cycle as the fault, whichever part found it")
        {
            struct Case
            {
                void (*breakIt)(FakeFurnace&);
                FaultCode expected;
                State state;
                std::uint8_t step;
            };
            const Case cases[] = {
                {[](FakeFurnace& f) { f.readings.caseTemp = 80.0F; }, FaultCode::CaseTooHot, State::ManualHolding, 0U},
                {[](FakeFurnace& f) { f.elementCurrent = 3.0F; }, FaultCode::NoHeatingCurrent, State::ManualHolding, 0U},
                {[](FakeFurnace& f) { f.elementCurrent = 61.0F; }, FaultCode::CurrentTooHigh, State::ManualHolding, 0U},
                {[](FakeFurnace& f) { f.isThermocoupleOut = true; }, FaultCode::KilnNotHeating, State::ManualHolding, 0U}};
            for (const Case& item : cases)
            {
                CAPTURE(ToText(item.expected));
                ControlFixture fixture;
                Hold(fixture, 500.0F);
                fixture.Run(5s);
                item.breakIt(fixture.furnace);
                RunToFault(fixture, 1h);
                const Snapshot snapshot = fixture.Get();
                CHECK(snapshot.fault == item.expected);
                CHECK(snapshot.faultRecord.code == item.expected);
                CHECK(snapshot.faultRecord.state == item.state);
                CHECK(snapshot.faultRecord.selfTestStep == item.step);
                CHECK(snapshot.faultRecord.targetTemp == Approx(500.0F));
                CHECK(snapshot.faultRecord.outputs.closeK1);
                CHECK(snapshot.faultRecord.outputs.ssr.mode == SsrMode::Regulate);
                if (item.expected == FaultCode::NoHeatingCurrent || item.expected == FaultCode::CurrentTooHigh)
                {
                    CHECK(snapshot.faultRecord.readings.current == Approx(fixture.furnace.elementCurrent));
                }
                CHECK_FALSE(snapshot.outputs.closeK1);
                CHECK(snapshot.outputs.ssr.mode == SsrMode::Off);
            }
        }

        TEST_CASE("A failed power check records its step in the same cycle")
        {
            ControlFixture fixture;
            fixture.furnace.elementFailed = true;
            fixture.Send(CommandId::SelectManual);
            REQUIRE(fixture.SetTemp(500.0F) == Result::Accepted);
            RunToFault(fixture, 5s);
            CHECK(fixture.Get().faultRecord.code == FaultCode::NoHeatingCurrent);
            CHECK(fixture.Get().faultRecord.state == State::ManualChecking);
            CHECK(fixture.Get().faultRecord.selfTestStep == 4U);
        }

        TEST_CASE("A profile's step is recorded, and there is no target without a run")
        {
            ControlFixture running;
            running.Load(ControlFixture::TwoSegments());
            REQUIRE(running.Jump(20min) == Result::Accepted);
            REQUIRE(running.Start() == Result::Accepted);
            REQUIRE(running.RunUntil(State::ProfileRunning, 5s));
            running.furnace.readings.caseTemp = 80.0F;
            RunToFault(running, 1s);
            CHECK(running.Get().faultRecord.segment == 2U);

            ControlFixture off;
            off.furnace.readings.caseTemp = 80.0F;
            RunToFault(off, 1s);
            CHECK(off.Get().faultRecord.segment == 0U);
            CHECK(off.Get().faultRecord.targetTemp == 0.0F);
            CHECK(off.Get().targetTemp == 0.0F);
        }

        TEST_CASE("A new fault doesn't keep the time of one from before a restart")
        {
            FakeFurnace furnace;
            Mailbox mailbox;
            ControlLoop loop(furnace, mailbox, ControlConfig{}, ControlFixture::MakePid());
            SavedSafety saved;
            saved.fault.code = FaultCode::CaseTooHot;
            saved.fault.timeMs = 123456;
            loop.Restore(saved);
            loop.Cycle(100ms);
            CHECK(mailbox.GetSnapshot().faultRecord.timeMs == 123456);

            Command command;
            command.id = CommandId::ClearFault;
            REQUIRE(mailbox.Submit(command));
            loop.Cycle(100ms);
            REQUIRE(mailbox.GetSnapshot().state == State::Off);
            furnace.readings.caseTemp = 80.0F;
            loop.Cycle(100ms);
            REQUIRE(mailbox.GetSnapshot().state == State::Fault);
            CHECK(mailbox.GetSnapshot().faultRecord.timeMs == 0);
        }

        TEST_CASE("There is nothing to clear without a fault")
        {
            ControlFixture fixture;
            CHECK(fixture.Send(CommandId::ClearFault) == Result::NotAllowedNow);
            CHECK(fixture.Get().state == State::Off);
        }
    }

    TEST_SUITE("New settings")
    {
        TEST_CASE("Every part of the control loop gets them")
        {
            ControlFixture fixture;
            ControlSettings settings = Settings();

            SUBCASE("Heat regulator and SSR window")
            {
                settings.config.lowTempMaxPower = 20.0F;
                settings.config.ssrWindow = 500ms;
                settings.config.ssrSwitchTime = 30ms;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                Hold(fixture, 200.0F);
                fixture.Run(1s);
                CHECK(fixture.Get().power == Approx(20.0F));
                CHECK(fixture.furnace.ssrCommand.window == Millis(500ms));
                CHECK(fixture.furnace.ssrCommand.switchTime == Millis(30ms));
            }
            SUBCASE("PID")
            {
                settings.pid.kp = 1.0F;
                settings.pid.ki = 0.0F;
                settings.pid.kd = 0.0F;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                Hold(fixture, 30.0F);
                CHECK(fixture.Get().power == Approx(10.0F).epsilon(0.1));
            }
            SUBCASE("Power check and K1's fault")
            {
                fixture.furnace.k1Delay = 600ms;
                settings.config.contactorSettleTime = 1000ms;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                Hold(fixture, 200.0F);
                CHECK(fixture.Get().fault == FaultCode::None);
            }
            SUBCASE("Current limits")
            {
                fixture.furnace.elementCurrent = 10.0F;
                settings.config.minOnCurrent = 15.0F;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                fixture.Send(CommandId::SelectManual);
                REQUIRE(fixture.SetTemp(200.0F) == Result::Accepted);
                RunToFault(fixture, 5s);
                CHECK(fixture.Get().fault == FaultCode::NoHeatingCurrent);
            }
            SUBCASE("Failed SSR checks")
            {
                settings.config.ssrCheckFailLimit = 1U;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                Hold(fixture, 200.0F);
                fixture.Run(1s);
                fixture.furnace.elementCurrent = 3.0F;
                RunToFault(fixture, 10s);
                CHECK(fixture.Get().failedSsrChecks == 1U);
            }
            SUBCASE("No-rise time")
            {
                settings.config.noRiseTime = 1min;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                fixture.furnace.isThermocoupleOut = true;
                Hold(fixture, 500.0F);
                RunToFault(fixture, 3min);
                CHECK(fixture.Get().fault == FaultCode::KilnNotHeating);
            }
            SUBCASE("Temperature limits")
            {
                settings.config.maxCaseTemp = 50.0F;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                fixture.furnace.readings.caseTemp = 60.0F;
                RunToFault(fixture, 1s);
                CHECK(fixture.Get().fault == FaultCode::CaseTooHot);
            }
            SUBCASE("Bad readings allowed")
            {
                settings.config.kilnSensor.faultLimit = 2U;
                settings.config.caseSensor.faultLimit = 2U;
                REQUIRE(fixture.Configure(settings) == Result::Accepted);
                SUBCASE("Kiln")
                {
                    fixture.furnace.readings.isKilnValid = false;
                }
                SUBCASE("Case")
                {
                    fixture.furnace.readings.isCaseValid = false;
                }
                fixture.Run(200ms);
                CHECK(fixture.Get().state == State::Fault);
            }
        }

        TEST_CASE("A backup's measurements replace the calibration and correct the energy, but keep the sensor's zero")
        {
            for (const bool isCalibrated : {true, false})
            {
                ControlFixture fixture;
                fixture.furnace.sensorGain = 0.5F;
                fixture.furnace.sensorOffset = 1.0F;
                fixture.furnace.elementCurrent = 40.0F;
                fixture.furnace.readings.kilnTemp = 300.0F;
                Hold(fixture, 900.0F);
                fixture.Run(10s);
                REQUIRE(Calibrate(fixture, 40.0F) == Result::Accepted);
                fixture.Send(CommandId::Stop);
                fixture.Run(1s);
                const double before = fixture.Get().holdCharge;
                REQUIRE(before > 0.0);

                Measurements measurements;
                measurements.calibration = Calibration{0.3F, 1.0F, 50.0F, isCalibrated};
                REQUIRE(fixture.Configure(Settings(), measurements) == Result::Accepted);
                const Snapshot snapshot = fixture.Get();
                CHECK(snapshot.calibration.zero == Approx(1.0F));
                CHECK(snapshot.calibration.factor == Approx(isCalibrated ? 1.0F : 2.0F));
                CHECK(snapshot.holdCharge == Approx(isCalibrated ? before / 2.0 : before));
                CHECK(snapshot.expectedCurrent == Approx(isCalibrated ? 20.0F : 40.0F).epsilon(0.01));
            }
        }
    }

    TEST_SUITE("What the control loop remembers")
    {
        TEST_CASE("The SSR gets the measured mains cycle, if it's a possible one")
        {
            struct Case
            {
                Micros measured;
                Micros expected;
            };
            for (const Case& item : {Case{20000us, 20000us}, Case{14286us, 14286us}, Case{25000us, 25000us}, Case{14285us, 16667us},
                                     Case{25001us, 16667us}, Case{0us, 16667us}})
            {
                ControlFixture fixture;
                fixture.furnace.readings.mainsCycle = item.measured;
                fixture.Run(200ms);
                CHECK(fixture.furnace.ssrCommand.mainsCycle == item.expected);
            }
        }

        TEST_CASE("Failed SSR checks from before a stop don't count in the next hold")
        {
            ControlFixture fixture;
            Hold(fixture, 200.0F);
            fixture.Run(5s);
            const auto failTo = [&fixture](std::uint32_t aCount)
            {
                fixture.furnace.elementCurrent = 3.0F;
                for (int i = 0; i < 200 && fixture.Get().failedSsrChecks < aCount; ++i)
                {
                    fixture.Run(ControlFixture::CYCLE);
                }
                CHECK(fixture.Get().failedSsrChecks == aCount);
            };
            failTo(2U);
            fixture.furnace.elementCurrent = 20.0F;
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            REQUIRE(fixture.SetTemp(200.0F) == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            failTo(4U);
            CHECK(fixture.Get().fault == FaultCode::None);
            failTo(5U);
            CHECK(fixture.Get().fault == FaultCode::NoHeatingCurrent);
        }

        TEST_CASE("Calibrating needs readings from this hold")
        {
            ControlFixture fixture;
            fixture.furnace.readings.kilnTemp = 300.0F;
            Hold(fixture, 900.0F);
            fixture.Run(10s);
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            Hold(fixture, 900.0F);
            CHECK(Calibrate(fixture, 20.0F) == Result::CalibrationNotReady);
            fixture.Run(10s);
            CHECK(Calibrate(fixture, 20.0F) == Result::Accepted);
        }

        TEST_CASE("Calibrating twice corrects a run's energy by the difference, and a refused one leaves it alone")
        {
            ControlFixture fixture;
            fixture.furnace.sensorGain = 0.5F;
            fixture.furnace.elementCurrent = 40.0F;
            fixture.furnace.readings.kilnTemp = 300.0F;
            fixture.Load(ControlFixture::MakeProfile({{900.0F, 0, 600}}));
            REQUIRE(fixture.Start() == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
            fixture.Run(20s);
            const double measured = fixture.Get().place.charge;
            CHECK(Calibrate(fixture, 500.0F) == Result::CalibrationImplausible);
            CHECK(fixture.Get().place.charge >= measured);
            CHECK(fixture.Get().elements.restartNumber == 0U);

            REQUIRE(Calibrate(fixture, 40.0F) == Result::Accepted);
            const double first = fixture.Get().place.charge;
            CHECK(first == Approx(measured * 2.0).epsilon(0.02));
            REQUIRE(Calibrate(fixture, 30.0F) == Result::Accepted);
            CHECK(fixture.Get().place.charge == Approx(first * 0.75).epsilon(0.02));
        }

        TEST_CASE("Once calibrated, the peak is in amps too")
        {
            ControlFixture fixture;
            fixture.furnace.sensorGain = 0.5F;
            fixture.furnace.elementCurrent = 40.0F;
            fixture.furnace.readings.kilnTemp = 300.0F;
            Hold(fixture, 900.0F);
            fixture.Run(10s);
            REQUIRE(Calibrate(fixture, 40.0F) == Result::Accepted);
            fixture.Run(1s);
            fixture.furnace.elementCurrent = 55.0F; // 27.5 from the sensor, and the limit is 52
            fixture.Run(300ms);
            CHECK(fixture.Get().fault == FaultCode::CurrentTooHigh);
        }

        TEST_CASE("What the PID built up is forgotten when the heat stops")
        {
            ControlFixture fixture;
            fixture.furnace.heatRate = 0.0F;
            fixture.furnace.readings.kilnTemp = 398.0F;
            Hold(fixture, 400.0F);
            const float fresh = fixture.Get().power;
            fixture.Run(1min);
            const float later = fixture.Get().power;
            CHECK(later > fresh + 15.0F);
            fixture.Send(CommandId::Stop);
            CHECK(fixture.Get().power == 0.0F);
            fixture.Run(1s);
            fixture.furnace.readings.kilnTemp = 398.0F;
            REQUIRE(fixture.SetTemp(400.0F) == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            CHECK(fixture.Get().power == Approx(fresh).epsilon(0.05));
        }

        TEST_CASE("Without K1 or K2 there is no power, and no energy is counted")
        {
            for (const bool isK1 : {true, false})
            {
                CAPTURE(isK1);
                ControlFixture fixture;
                Hold(fixture, 200.0F);
                fixture.Run(5s);
                (isK1 ? fixture.furnace.k1StuckOpen : fixture.furnace.elementFailed) = true;
                fixture.Run(ControlFixture::CYCLE); // The SSR is still on for part of this one
                fixture.furnace.readings.isK2Closed = isK1;
                const Totals before = fixture.Get().totals;
                CHECK(before.charge > 0.0);
                fixture.Run(ControlFixture::CYCLE);
                CHECK(fixture.Get().state == (isK1 ? State::ManualHolding : State::ManualIdle));
                CHECK(fixture.Get().power == 0.0F);
                CHECK(fixture.furnace.ssrCommand.mode == SsrMode::Off);
                CHECK(fixture.Get().totals.charge == before.charge);
                CHECK(fixture.Get().totals.power == before.power);
            }
        }

        TEST_CASE("A report never includes the window that a stop cut short")
        {
            ControlFixture fixture;
            ControlSettings settings = Settings();
            settings.config.ssrWindow = 10s;
            REQUIRE(fixture.Configure(settings) == Result::Accepted);
            Hold(fixture, 200.0F);
            fixture.Run(13s);
            REQUIRE(fixture.Get().ssrReport.number == 1U);
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            REQUIRE(fixture.SetTemp(200.0F) == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            fixture.Run(12s);
            const SsrReport report = fixture.Get().ssrReport;
            CHECK(report.number == 2U);
            CHECK(std::chrono::duration<double>(report.time).count() == Approx(10.0).epsilon(0.01));
            CHECK(std::chrono::duration<double>(report.onTime).count() == Approx(5.0).epsilon(0.02));
        }

        TEST_CASE("The snapshot shows the power check's step, and what the outputs are doing")
        {
            ControlFixture fixture;
            CHECK(fixture.Get().selfTestStep == PowerSelfTest::Step::Idle);
            fixture.Send(CommandId::SelectManual);
            REQUIRE(fixture.SetTemp(200.0F) == Result::Accepted);
            fixture.Run(100ms);
            CHECK(fixture.Get().selfTestStep == PowerSelfTest::Step::AllOff);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            CHECK(fixture.Get().selfTestStep == PowerSelfTest::Step::Idle);
            CHECK(fixture.Get().outputs.closeK1);
            fixture.Run(200ms);
            CHECK(fixture.Get().outputs.ssr.mode == SsrMode::Regulate);
        }

        TEST_CASE("After a restart, the expected current is the one it was calibrated with")
        {
            FakeFurnace furnace;
            Mailbox mailbox;
            ControlLoop loop(furnace, mailbox, ControlConfig{}, ControlFixture::MakePid());
            SavedSafety saved;
            saved.calibration = Calibration{0.0F, 1.0F, 25.0F, true};
            loop.Restore(saved);
            loop.Cycle(100ms);
            CHECK(mailbox.GetSnapshot().expectedCurrent == Approx(25.0F));
        }
    }
}
