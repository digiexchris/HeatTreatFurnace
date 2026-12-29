#include <doctest/doctest.h>
#include "FakeFurnace.hpp"
#include "Control/ElementTable.hpp"

#include <cmath>
#include <initializer_list>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;

    namespace
    {
        using doctest::Approx;

        void Track(ElementTable& aTable, float aTemp, float aReading, float aFactor = 1.0F, int aCount = 5)
        {
            for (int i = 0; i < aCount; ++i)
            {
                aTable.Track(aTemp, aReading, aFactor);
            }
        }

        /// Heats through 3 bands
        void Run(ElementTable& aTable, float aCurrent)
        {
            for (const float temp : {110.0F, 160.0F, 210.0F})
            {
                Track(aTable, temp, aCurrent);
            }
            aTable.EndRun(1.0F);
        }

        Result Send(ControlFixture& aFixture, CommandId anId, float aCurrent = 0.0F)
        {
            Command command;
            command.id = anId;
            command.current = aCurrent;
            return aFixture.Send(command);
        }

        void Hold(ControlFixture& aFixture, float aTemp)
        {
            aFixture.Send(CommandId::SelectManual);
            REQUIRE(aFixture.SetTemp(aTemp) == Result::Accepted);
            REQUIRE(aFixture.RunUntil(State::ManualHolding, 5s));
        }
    }

    TEST_SUITE("Element current table")
    {
        TEST_CASE("Each band of 50 degrees is learned from its first few readings")
        {
            ElementTable table;
            Track(table, 100.0F, 10.0F, 2.0F, 4);
            CHECK_FALSE(table.GetCurrent(100.0F).has_value());
            CHECK_FALSE(table.GetReference(100.0F).has_value());
            Track(table, 100.0F, 10.0F, 2.0F, 1);
            CHECK(table.GetCurrent(100.0F).value() == Approx(20.0F));
            CHECK(table.GetCurrent(149.9F).value() == Approx(20.0F));
            CHECK_FALSE(table.GetCurrent(150.0F).has_value());
            CHECK_FALSE(table.GetCurrent(99.9F).has_value());
            CHECK(table.GetReference(1200.0F).value() == Approx(20.0F));

            Track(table, 700.0F, 9.0F, 2.0F);
            CHECK(table.GetReference(380.0F).value() == Approx(20.0F));
            CHECK(table.GetReference(460.0F).value() == Approx(18.0F));
        }

        TEST_CASE("Nothing is learned before calibration, but its readings count afterwards")
        {
            ElementTable table;
            Track(table, 100.0F, 10.0F, 0.0F, 50);
            CHECK_FALSE(table.GetCurrent(100.0F).has_value());
            CHECK(table.HasRun());
            table.Restart(3.0F);
            CHECK(table.GetCurrent(100.0F).value() == Approx(30.0F));
            CHECK(table.GetReport().restartNumber == 1U);

            ElementTable never;
            Track(never, 100.0F, 10.0F, 0.0F, 50);
            never.EndRun(0.0F);
            CHECK_FALSE(never.HasRun());
            CHECK_FALSE(never.GetCurrent(100.0F).has_value());
        }

        TEST_CASE("Any temperature is safe, and readings that aren't numbers are ignored")
        {
            ElementTable table;
            Track(table, NAN, 10.0F);
            Track(table, 100.0F, INFINITY);
            CHECK_FALSE(table.HasRun());
            Track(table, -30.0F, 10.0F);
            Track(table, 9000.0F, 8.0F);
            CHECK(table.GetCurrent(20.0F).value() == Approx(10.0F));
            CHECK(table.GetCurrent(1390.0F).value() == Approx(8.0F));
            CHECK(table.GetCurrent(NAN).has_value());
        }

        TEST_CASE("The energy's current follows ageing slowly, and the reference stays")
        {
            ElementTable table;
            Run(table, 30.0F);
            CHECK(table.GetReport().ageing == Approx(0.0F));
            CHECK(table.GetReport().runNumber == 1U);
            Run(table, 27.0F);
            CHECK(table.GetCurrent(110.0F).value() == Approx(29.25F));
            CHECK(table.GetReference(110.0F).value() == Approx(30.0F));
            CHECK(table.GetReport().runDrift == Approx(-0.1F));
            CHECK(table.GetReport().ageing == Approx(-0.025F));
            for (int i = 0; i < 30; ++i)
            {
                Run(table, 27.0F);
            }
            CHECK(table.GetCurrent(110.0F).value() == Approx(27.0F).epsilon(0.001));
            CHECK(table.GetReference(110.0F).value() == Approx(30.0F));
        }

        TEST_CASE("The first run in a band counts all of its readings, not just the first few")
        {
            ElementTable table;
            Track(table, 110.0F, 40.0F, 1.0F, 5);
            Track(table, 110.0F, 30.0F, 1.0F, 995);
            table.EndRun(1.0F);
            CHECK(table.GetCurrent(110.0F).value() == Approx(30.05F));
            CHECK(table.GetReference(110.0F).value() == Approx(30.05F));
        }

        TEST_CASE("Runs that cover fewer than 3 bands say nothing about ageing")
        {
            ElementTable table;
            Run(table, 30.0F);
            Track(table, 110.0F, 20.0F);
            Track(table, 160.0F, 20.0F);
            Track(table, 210.0F, 20.0F, 1.0F, 4);
            table.EndRun(1.0F);
            CHECK(table.GetReport().runNumber == 1U);
        }

        TEST_CASE("One odd band doesn't change a run's result")
        {
            for (const float odd : {110.0F, 160.0F, 210.0F})
            {
                CAPTURE(odd);
                ElementTable table;
                Run(table, 30.0F);
                for (const float temp : {110.0F, 160.0F, 210.0F})
                {
                    Track(table, temp, temp == odd ? 15.0F : 29.4F);
                }
                table.EndRun(1.0F);
                CHECK(table.GetReport().runDrift == Approx(-0.02F));
            }
        }

        TEST_CASE("A band first reached after ageing gets the reference it would have had")
        {
            for (const bool isSameRun : {true, false})
            {
                ElementTable table;
                Run(table, 30.0F);
                for (int i = 0; i < 40; ++i)
                {
                    Run(table, 24.0F);
                }
                if (isSameRun)
                {
                    Track(table, 210.0F, 24.0F);
                }
                Track(table, 260.0F, 20.0F);
                CHECK(table.GetCurrent(260.0F).value() == Approx(20.0F));
                CHECK(table.GetReference(260.0F).value() == Approx(25.0F).epsilon(0.001));
            }
        }

        TEST_CASE("Elements that draw less than an amp are measured too")
        {
            ElementTable table;
            Run(table, 0.4F);
            CHECK(table.GetCurrent(110.0F).value() == Approx(0.4F));
            CHECK(table.GetReference(1200.0F).value() == Approx(0.4F));
            Run(table, 0.36F);
            CHECK(table.GetReport().runNumber == 2U);
            CHECK(table.GetReport().runDrift == Approx(-0.1F));
            CHECK(table.GetReport().ageing == Approx(-0.025F));
        }

        TEST_CASE("The first and last bands count like the others")
        {
            ElementTable table;
            for (const float temp : {-30.0F, 60.0F, 9000.0F})
            {
                Track(table, temp, 10.0F, 2.0F);
            }
            table.EndRun(2.0F);
            CHECK(table.GetReport().runNumber == 1U);
            CHECK(table.GetCurrent(NAN).value() == Approx(20.0F));
            CHECK(table.GetCurrent(0.0F).value() == Approx(20.0F));
            CHECK_FALSE(table.GetCurrent(1349.0F).has_value());
            CHECK(table.GetCurrent(1350.0F).value() == Approx(20.0F));

            ElementTable first;
            Track(first, 20.0F, 10.0F);
            CHECK(first.GetReference(1000.0F).value() == Approx(10.0F));
            ElementTable second;
            Track(second, 60.0F, 10.0F);
            CHECK_FALSE(second.GetCurrent(20.0F).has_value());
        }

        TEST_CASE("The result of a run is the middle one of its bands, or halfway between the middle two")
        {
            const auto getDrift = [](std::initializer_list<float> someCurrents)
            {
                ElementTable table;
                for (const bool isAged : {false, true})
                {
                    float temp = 110.0F;
                    for (const float current : someCurrents)
                    {
                        Track(table, temp, isAged ? current : 100.0F);
                        temp += 50.0F;
                    }
                    table.EndRun(1.0F);
                }
                return table.GetReport().runDrift;
            };
            CHECK(getDrift({90.0F, 99.0F, 95.0F, 98.0F, 91.0F}) == Approx(-0.05F));
            CHECK(getDrift({90.0F, 99.0F, 95.0F, 97.0F}) == Approx(-0.04F));
        }

        TEST_CASE("Ageing from only two bands is their average")
        {
            ElementBands bands{};
            bands.at(2) = ElementBand{90.0F, 100.0F};
            bands.at(3) = ElementBand{80.0F, 100.0F};
            bands.at(5) = ElementBand{0.0F, 100.0F};
            ElementTable table;
            table.Restore(bands);
            CHECK(table.GetReport().ageing == Approx(-0.15F));
            table.Restart(0.0F);
            CHECK(table.GetReport().ageing == 0.0F);
        }

        TEST_CASE("Five readings in this run are enough to compare a new band with")
        {
            ElementTable table;
            Run(table, 30.0F);
            Track(table, 210.0F, 24.0F, 1.0F, 5);
            Track(table, 260.0F, 20.0F);
            CHECK(table.GetReference(260.0F).value() == Approx(25.0F));
        }

        TEST_CASE("The change number moves whenever a band is learned, so that it's saved")
        {
            ElementTable table;
            Track(table, 110.0F, 30.0F);
            CHECK(table.GetReport().changeNumber == 1U);
            Track(table, 160.0F, 30.0F);
            CHECK(table.GetReport().changeNumber == 2U);
            table.EndRun(1.0F);
            CHECK(table.GetReport().changeNumber == 3U);
        }

        TEST_CASE("Restoring a backup drops what this run has measured")
        {
            ElementTable table;
            Run(table, 30.0F);
            for (const float temp : {110.0F, 160.0F, 210.0F})
            {
                Track(table, temp, 20.0F);
            }
            ElementBands bands{};
            bands.at(2) = ElementBand{50.0F, 50.0F};
            table.Replace(bands);
            CHECK_FALSE(table.HasRun());
            CHECK(table.GetReport().runNumber == 1U);
            CHECK(table.GetCurrent(110.0F).value() == Approx(50.0F));
            CHECK_FALSE(table.GetCurrent(160.0F).has_value());
        }

        TEST_CASE("What was saved comes back")
        {
            ElementTable before;
            Run(before, 30.0F);
            Run(before, 24.0F);
            ElementTable after;
            after.Restore(before.GetReport().bands);
            CHECK(after.GetCurrent(110.0F).value() == Approx(28.5F));
            CHECK(after.GetReference(110.0F).value() == Approx(30.0F));
            CHECK(after.GetReport().ageing == Approx(-0.05F));
        }
    }

    TEST_SUITE("Element current while heating")
    {
        TEST_CASE("The current limits follow the temperature, so hot elements aren't a fault")
        {
            ControlFixture fixture;
            fixture.furnace.heatRate = 5.0F;
            fixture.furnace.readings.kilnTemp = 260.0F;
            Hold(fixture, 1100.0F);
            fixture.Run(10s);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 20.0F) == Result::Accepted);
            // Falls by half in all, more than the 30% allowed from one band to the next
            while (fixture.furnace.readings.kilnTemp < 1090.0F && fixture.Get().fault == FaultCode::None)
            {
                fixture.furnace.elementCurrent = 20.0F * (1.0F - ((fixture.furnace.readings.kilnTemp - 300.0F) / 1600.0F));
                fixture.Run(ControlFixture::CYCLE);
            }
            CHECK(fixture.Get().fault == FaultCode::None);
            CHECK(fixture.Get().expectedCurrent == Approx(10.2F).epsilon(0.03));

            fixture.furnace.elementCurrent = 6.0F;
            fixture.Run(60s);
            CHECK(fixture.Get().fault == FaultCode::NoHeatingCurrent);
        }

        TEST_CASE("Energy uses the table, and the time before a band was known still counts")
        {
            ControlFixture fixture;
            Hold(fixture, 49.0F);
            fixture.Run(30s);
            CHECK_FALSE(fixture.Get().isLearningCurrent);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 20.0F) == Result::Accepted);
            CHECK_FALSE(fixture.Get().isLearningCurrent);
            const double before = fixture.Get().holdCharge;
            fixture.furnace.elementCurrent = 22.0F; // Not learned until the hold is over
            fixture.Run(30s);
            const double seconds = (fixture.Get().holdCharge - before) / 20.0;
            CHECK(fixture.Get().expectedCurrent == Approx(20.0F));
            CHECK(seconds > 5.0);

            fixture.furnace.elementCurrent = 20.0F;
            fixture.furnace.readings.kilnTemp = 260.0F;
            fixture.SetTemp(600.0F);
            fixture.Run(200ms);
            CHECK(fixture.Get().isLearningCurrent);
            const double unknown = fixture.Get().holdCharge;
            fixture.Run(3s);
            CHECK(fixture.Get().holdCharge > unknown + 20.0);
            fixture.Run(20s);
            CHECK_FALSE(fixture.Get().isLearningCurrent);
        }

        TEST_CASE("Calibrating corrects the energy already counted in this run and hold")
        {
            ControlFixture fixture;
            fixture.furnace.sensorGain = 0.5F;
            fixture.furnace.elementCurrent = 40.0F;
            fixture.furnace.readings.kilnTemp = 300.0F;
            Hold(fixture, 900.0F);
            fixture.Run(20s);
            const double before = fixture.Get().holdCharge;
            CHECK(before > 0.0);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 40.0F) == Result::Accepted);
            CHECK(fixture.Get().holdCharge == Approx(before * 2.0).epsilon(0.02));
        }

        TEST_CASE("New elements are learned again without another clamp meter reading")
        {
            ControlFixture fixture;
            CHECK(Send(fixture, CommandId::LearnCurrent) == Result::NotAllowedNow);
            fixture.furnace.sensorGain = 0.5F;
            fixture.furnace.elementCurrent = 40.0F;
            fixture.furnace.readings.kilnTemp = 300.0F;
            Hold(fixture, 900.0F);
            fixture.Run(20s);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 40.0F) == Result::Accepted);
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            REQUIRE(Send(fixture, CommandId::LearnCurrent) == Result::Accepted);
            CHECK(fixture.Get().calibration.isCalibrated);
            CHECK(fixture.Get().elements.restartNumber == 2U);

            // Far outside the old elements' limits
            fixture.furnace.elementCurrent = 20.0F;
            Hold(fixture, 900.0F);
            fixture.Run(20s);
            CHECK(fixture.Get().fault == FaultCode::None);
            CHECK(fixture.Get().expectedCurrent == Approx(20.0F));
        }

        TEST_CASE("A run is measured until it's over, across stops")
        {
            ControlFixture fixture;
            fixture.furnace.heatRate = 5.0F;
            fixture.furnace.readings.kilnTemp = 260.0F;
            Hold(fixture, 900.0F);
            fixture.Run(10s);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 20.0F) == Result::Accepted);
            fixture.Run(60s);
            CHECK(fixture.Get().elements.runNumber == 0U);
            fixture.Send(CommandId::Stop);
            fixture.Run(200ms);
            CHECK(fixture.Get().elements.runNumber == 1U);
            CHECK(std::fabs(fixture.Get().elements.runDrift) < 0.01F);

            fixture.Send(CommandId::SelectProfile);
            fixture.furnace.readings.kilnTemp = 260.0F;
            fixture.furnace.elementCurrent = 18.0F;
            REQUIRE(fixture.Load(ControlFixture::MakeProfile({{900.0F, 200, 600}})) == Result::Accepted);
            REQUIRE(fixture.Start() == Result::Accepted);
            REQUIRE(fixture.RunUntil(State::ProfileRunning, 5s));
            REQUIRE(fixture.Jump(120s) == Result::Accepted);
            fixture.Run(60s);
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            CHECK(fixture.Get().elements.runNumber == 1U);
            fixture.Send(CommandId::Clear);
            fixture.Run(200ms);
            CHECK(fixture.Get().elements.runNumber == 2U);
            CHECK(fixture.Get().elements.runDrift == Approx(-0.1F).epsilon(0.02));
        }

        TEST_CASE("Pausing for the lid doesn't end the run being measured")
        {
            ControlFixture fixture;
            fixture.furnace.heatRate = 5.0F;
            fixture.furnace.readings.kilnTemp = 260.0F;
            Hold(fixture, 900.0F);
            fixture.Run(10s);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 20.0F) == Result::Accepted);
            fixture.Run(60s);
            fixture.furnace.readings.isLidClosed = false;
            fixture.Run(5s);
            REQUIRE(fixture.Get().state == State::ManualPaused);
            CHECK(fixture.Get().elements.runNumber == 0U);
            fixture.furnace.readings.isLidClosed = true;
            REQUIRE(fixture.RunUntil(State::ManualHolding, 10s));
            fixture.Run(1s);
            CHECK(fixture.Get().elements.runNumber == 0U);
            fixture.Send(CommandId::Stop);
            fixture.Run(200ms);
            CHECK(fixture.Get().elements.runNumber == 1U);
        }

        TEST_CASE("A hold started straight after another ends the first one's run")
        {
            ControlFixture fixture;
            fixture.furnace.heatRate = 5.0F;
            fixture.furnace.readings.kilnTemp = 260.0F;
            Hold(fixture, 900.0F);
            fixture.Run(10s);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 20.0F) == Result::Accepted);
            fixture.Run(60s);
            Command command;
            command.id = CommandId::Stop;
            REQUIRE(fixture.mailbox.Submit(command));
            command.id = CommandId::SetTemp;
            command.targetTemp = 900.0F;
            REQUIRE(fixture.mailbox.Submit(command));
            fixture.Run(ControlFixture::CYCLE);
            REQUIRE(fixture.Get().state == State::ManualChecking);
            CHECK(fixture.Get().elements.runNumber == 0U);
            REQUIRE(fixture.RunUntil(State::ManualHolding, 5s));
            CHECK(fixture.Get().elements.runNumber == 1U);
        }

        TEST_CASE("A failed check isn't part of the elements' current")
        {
            ControlFixture fixture;
            fixture.furnace.readings.kilnTemp = 300.0F;
            Hold(fixture, 900.0F);
            fixture.Run(10s);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 20.0F) == Result::Accepted);
            const std::uint32_t before = fixture.Get().failedSsrChecks;
            fixture.furnace.elementCurrent = 10.0F;
            for (int i = 0; i < 100 && fixture.Get().failedSsrChecks == before; ++i)
            {
                fixture.Run(ControlFixture::CYCLE);
            }
            CHECK(fixture.Get().failedSsrChecks == before + 1U);
            fixture.furnace.elementCurrent = 20.0F;
            fixture.Run(2s);
            fixture.Send(CommandId::Stop);
            fixture.Run(1s);
            CHECK(fixture.Get().fault == FaultCode::None);
            CHECK(fixture.Get().expectedCurrent == Approx(20.0F));
        }

        TEST_CASE("Learning again in the middle of a hold ignores what it measured before")
        {
            ControlFixture fixture;
            fixture.furnace.readings.kilnTemp = 300.0F;
            fixture.furnace.heatRate = 0.01F;
            Hold(fixture, 900.0F);
            fixture.Run(20s);
            REQUIRE(Send(fixture, CommandId::CalibrateCurrent, 20.0F) == Result::Accepted);
            fixture.furnace.elementCurrent = 15.0F;
            fixture.Run(200ms);
            REQUIRE(Send(fixture, CommandId::LearnCurrent) == Result::Accepted);
            fixture.Run(20s);
            CHECK(fixture.Get().expectedCurrent == Approx(15.0F).epsilon(0.01));
        }
    }
}
