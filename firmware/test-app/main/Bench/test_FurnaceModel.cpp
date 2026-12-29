#include <doctest/doctest.h>

#include "FurnaceBench/FurnaceModel.hpp"
#include "FurnaceBench/MainsWave.hpp"

#include <limits>
#include <utility>
#include <vector>

namespace FurnaceBench::Test
{
    using namespace std::chrono_literals;

    namespace
    {
        constexpr Coils ENABLED{false, true}; ///< K1's coil off, and K2 allowed
        constexpr Coils HEATING{true, true};

        /// How much one change of the furnace's condition warms it at full power for 100 ms, starting from the room's temperature
        double GetRise(Condition aCondition, double aValue, double aShare = 1.0)
        {
            FurnaceModel model;
            model.SetCondition(aCondition, aValue);
            model.SetKilnTemp(20.0);
            model.Heat(100ms, aShare);
            return model.GetKilnTemp() - 20.0;
        }
    }

    TEST_SUITE("Furnace model")
    {
        TEST_CASE("It warms by half a degree a second at full power, less with each weakness")
        {
            CHECK(GetRise(Condition::Speed, 1.0) == doctest::Approx(0.05));
            CHECK(GetRise(Condition::Speed, 1.0, 0.5) == doctest::Approx(0.025));
            CHECK(GetRise(Condition::Speed, 10.0) == doctest::Approx(0.5));
            CHECK(GetRise(Condition::LineVoltage, 50.0) == doctest::Approx(0.0125)); // Half the current too
            CHECK(GetRise(Condition::LineVoltage, 120.0) == doctest::Approx(0.072));
            CHECK(GetRise(Condition::ElementWear, 20.0) == doctest::Approx(0.04));
            CHECK(GetRise(Condition::HeaterPower, 300.0) == doctest::Approx(0.15));
            CHECK(GetRise(Condition::HeatCapacity, 200.0) == doctest::Approx(0.025));
            CHECK(GetRise(Condition::HeatCapacity, 50.0) == doctest::Approx(0.1));

            // Hot elements take less current. The furnace loses heat too
            FurnaceModel hot;
            hot.SetKilnTemp(1000.0);
            hot.Heat(1s, 1.0);
            CHECK(hot.GetKilnTemp() - 1000.0 == doctest::Approx(0.5 / 1.04 - 0.00035 * 980.0));
        }

        TEST_CASE("It cools towards the room, 8 times faster with the lid open")
        {
            FurnaceModel model;
            model.SetKilnTemp(1020.0);
            model.Heat(100ms, 0.0);
            CHECK(1020.0 - model.GetKilnTemp() == doctest::Approx(0.035));
            model.SetLid(true);
            model.SetKilnTemp(1020.0);
            model.Heat(100ms, 0.0);
            CHECK(1020.0 - model.GetKilnTemp() == doctest::Approx(0.28));
            model.SetCondition(Condition::RoomTemp, 50.0);
            model.SetKilnTemp(50.0);
            model.Heat(100s, 0.0);
            CHECK(model.GetKilnTemp() == doctest::Approx(50.0));
        }

        TEST_CASE("Element current follows the alloy's datasheet, and stays at its ends outside it")
        {
            FurnaceModel model;
            for (const auto& row : {std::pair{-50.0, 1.0}, {20.0, 1.0}, {400.0, 1.0}, {450.0, 1.005}, {500.0, 1.01}, {600.0, 1.02}, {700.0, 1.02}, {750.0, 1.025},
                                    {800.0, 1.03}, {900.0, 1.03}, {1000.0, 1.04}, {1100.0, 1.04}, {1200.0, 1.04}, {1300.0, 1.04}, {1350.0, 1.045}, {1400.0, 1.05}, {2000.0, 1.05}})
            {
                CAPTURE(row.first);
                model.SetKilnTemp(row.first);
                CHECK(model.GetElementCurrent() == doctest::Approx(30.0 / row.second).epsilon(1e-9));
            }
        }

        TEST_CASE("A thermocouple that's out of place settles near the room's temperature, and back once it's put right")
        {
            FurnaceModel model;
            model.HoldKilnTemp(1000.0);
            model.Heat(100ms, 0.0);
            CHECK(model.GetKilnProbeTemp() == 1000.0);
            model.SetFault(Fault::KilnProbeOutOfPlace, true);
            model.Heat(1s, 0.0);
            CHECK(model.GetKilnProbeTemp() == doctest::Approx(902.0)); // A tenth of the way each second
            model.HoldKilnTemp(500.0);
            CHECK(model.GetKilnProbeTemp() == doctest::Approx(902.0));
            model.Heat(20s, 0.0);
            CHECK(model.GetKilnProbeTemp() == doctest::Approx(20.0));
            model.SetFault(Fault::KilnProbeOutOfPlace, false);
            model.Heat(1s, 0.0);
            CHECK(model.GetKilnProbeTemp() == doctest::Approx(68.0));
            while (model.GetKilnProbeTemp() < 495.0)
            {
                model.Heat(100ms, 0.0);
            }
            model.Heat(1ms, 0.0);
            CHECK(model.GetKilnProbeTemp() == 500.0); // Then it follows exactly
        }

        TEST_CASE("A held temperature stays, until it's set or let go")
        {
            FurnaceModel model;
            model.HoldKilnTemp(500.0);
            CHECK(model.IsKilnHeld());
            CHECK(model.GetKilnTemp() == 500.0);
            model.Heat(100s, 1.0);
            CHECK(model.GetKilnTemp() == 500.0);
            model.HoldKilnTemp(std::nullopt);
            CHECK_FALSE(model.IsKilnHeld());
            CHECK(model.GetKilnTemp() == 500.0);
            model.Heat(1s, 0.0);
            CHECK(model.GetKilnTemp() < 500.0);
            model.HoldKilnTemp(600.0);
            model.SetKilnTemp(700.0);
            CHECK_FALSE(model.IsKilnHeld());
            model.Heat(1s, 0.0);
            CHECK(model.GetKilnTemp() < 700.0);
            CHECK(model.GetKilnTemp() > 699.0);

            CHECK(model.GetCaseTemp() == doctest::Approx(20.0 + (model.GetKilnTemp() - 20.0) * 0.03));
            CHECK(model.GetBoardTemp() == doctest::Approx(25.0 + (model.GetCaseTemp() - 20.0) * 0.6));
            model.HoldCaseTemp(70.0);
            CHECK(model.GetCaseTemp() == 70.0);
            CHECK(model.GetBoardTemp() == doctest::Approx(55.0));
        }

        TEST_CASE("Each contactor moves exactly after its delay")
        {
            FurnaceModel model;
            model.SetCondition(Condition::K1Delay, 70.0);
            model.SetCondition(Condition::K2Delay, 30.0);
            model.Switch(1ms, ENABLED);
            model.PressOn();
            model.Switch(1ms, HEATING); // Both coils switch on here
            model.Switch(29ms, HEATING);
            CHECK_FALSE(model.IsK2Closed());
            model.Switch(1ms, HEATING);
            CHECK(model.IsK2Closed());
            CHECK_FALSE(model.CanConduct());
            model.Switch(39ms, HEATING);
            CHECK_FALSE(model.IsK1Closed());
            model.Switch(1ms, HEATING);
            CHECK(model.IsK1Closed());
            CHECK(model.CanConduct());

            model.PressOff();
            model.Switch(1ms, ENABLED);
            model.Switch(29ms, ENABLED);
            CHECK(model.IsK2Closed());
            model.Switch(1ms, ENABLED);
            CHECK_FALSE(model.IsK2Closed());
            CHECK(model.IsK1Closed());
            model.Switch(40ms, ENABLED);
            CHECK_FALSE(model.IsK1Closed());
        }

        TEST_CASE("A press of ON lasts 200 ms, for a controller that's just about to allow it")
        {
            for (const bool isInTime : {true, false})
            {
                CAPTURE(isInTime);
                FurnaceModel model;
                model.Switch(1ms, Coils{});
                model.PressOn();
                model.Switch(isInTime ? 199ms : 200ms, Coils{});
                model.Switch(1ms, ENABLED);
                model.Switch(50ms, ENABLED);
                CHECK(model.IsK2Closed() == isInTime);
            }
            FurnaceModel model;
            model.Switch(1ms, Coils{});
            model.PressOn();
            model.Reset(); // Which also lets go of ON
            model.Switch(1ms, ENABLED);
            model.Switch(50ms, ENABLED);
            CHECK_FALSE(model.IsK2Closed());
        }

        TEST_CASE("Contactors that are stuck stay so, whatever their coils do")
        {
            FurnaceModel model;
            model.SetFault(Fault::K2StuckOpen, true);
            model.SetFault(Fault::K1StuckOpen, true);
            model.Switch(1ms, HEATING);
            model.PressOn();
            model.Switch(1s, HEATING);
            model.Switch(1s, HEATING);
            CHECK_FALSE(model.IsK2Closed());
            CHECK_FALSE(model.IsK1Closed());
            model.ClearFaults();
            model.Switch(1s, HEATING);
            CHECK(model.IsK2Closed());
            CHECK(model.IsK1Closed());
            model.SetFault(Fault::K2StuckClosed, true);
            model.SetFault(Fault::K1StuckClosed, true);
            model.PressOff();
            model.Switch(1s, Coils{});
            model.Switch(1s, Coils{});
            CHECK(model.IsK2Closed());
            CHECK(model.IsK1Closed());
            model.ClearFaults();
            model.Switch(1s, Coils{});
            CHECK_FALSE(model.IsK2Closed());
            CHECK_FALSE(model.IsK1Closed());
        }

        TEST_CASE("The watchdog trips exactly at its timeout, and only a reset clears it")
        {
            FurnaceModel model;
            model.Switch(1000s, ENABLED);
            CHECK_FALSE(model.IsWatchdogTripped()); // There isn't one yet
            model.SetWatchdogTimeout(8s);
            model.Switch(7999ms, ENABLED);
            model.PulseWatchdog();
            model.Switch(7999ms, ENABLED);
            CHECK_FALSE(model.IsWatchdogTripped());
            model.SetWatchdogTimeout(8s); // Starts again
            model.Switch(7999ms, ENABLED);
            CHECK_FALSE(model.IsWatchdogTripped());
            model.PressOn();
            model.Switch(1ms, ENABLED);
            CHECK(model.IsWatchdogTripped());
            model.PulseWatchdog();
            model.Switch(1s, ENABLED);
            CHECK(model.IsWatchdogTripped());
            CHECK_FALSE(model.IsK2Closed());

            model.PulseWatchdog();
            model.Switch(5s, ENABLED);
            model.Reset();
            CHECK_FALSE(model.IsWatchdogTripped());
            model.Switch(7999ms, ENABLED);
            CHECK_FALSE(model.IsWatchdogTripped()); // The time started again too
        }

        TEST_CASE("A reset drops K2")
        {
            FurnaceModel model;
            model.Switch(1ms, ENABLED);
            model.PressOn();
            model.Switch(1s, ENABLED);
            model.Switch(1s, ENABLED);
            REQUIRE(model.IsK2Closed());
            model.Reset();
            model.Switch(1ms, ENABLED);
            model.Switch(50ms, ENABLED);
            CHECK_FALSE(model.IsK2Closed());
        }

        TEST_CASE("A chattering lid switch changes every 300 ms")
        {
            FurnaceModel model;
            model.SetFault(Fault::LidSwitchChattering, true);
            model.Switch(299ms, ENABLED);
            for (int i = 0; i < 6; ++i)
            {
                CAPTURE(i);
                CHECK(model.IsLidFeedbackClosed() == (i % 2 == 0));
                model.Switch(1ms, ENABLED);
                CHECK(model.IsLidFeedbackClosed() == (i % 2 != 0));
                model.Switch(299ms, ENABLED);
            }
        }

        TEST_CASE("Every condition starts normal, keeps to its limits, and ignores what isn't a number")
        {
            FurnaceModel model;
            for (std::size_t i = 0U; i < CONDITIONS.size(); ++i)
            {
                CAPTURE(CONDITIONS[i].name);
                const auto condition = static_cast<Condition>(i);
                CHECK(model.GetCondition(condition) == CONDITIONS[i].normal);
                model.SetCondition(condition, CONDITIONS[i].highest + 1.0);
                CHECK(model.GetCondition(condition) == CONDITIONS[i].highest);
                model.SetCondition(condition, CONDITIONS[i].lowest - 1.0);
                CHECK(model.GetCondition(condition) == CONDITIONS[i].lowest);
                model.SetCondition(condition, std::numeric_limits<double>::quiet_NaN());
                model.SetCondition(condition, std::numeric_limits<double>::infinity());
                CHECK(model.GetCondition(condition) == CONDITIONS[i].lowest);
            }
        }

        TEST_CASE("The current is a sine wave that goes up first")
        {
            WaveSettings settings;
            settings.peak = 100 * 256;
            settings.canConduct = true;
            MainsWave wave;
            std::vector<int> heights;
            for (std::uint32_t i = 0U; i < MainsWave::SAMPLES_PER_CYCLE; ++i)
            {
                heights.push_back(static_cast<int>(wave.Step(true, settings)) - 128);
            }
            constexpr std::size_t QUARTER = MainsWave::SAMPLES_PER_CYCLE / 4U;
            CHECK(heights[0] == 0);
            CHECK(heights[QUARTER] == 100);
            CHECK(heights[2U * QUARTER] == 0);
            CHECK(heights[3U * QUARTER] == -100);
            CHECK(heights[QUARTER / 3U] == doctest::Approx(48.0).epsilon(0.05));
        }
    }
}
