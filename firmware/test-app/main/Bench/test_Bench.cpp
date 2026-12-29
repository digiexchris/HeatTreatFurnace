#include <doctest/doctest.h>

#include "FurnaceBench/Bench.hpp"
#include "Panel/PanelInput.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>

namespace FurnaceBench::Test
{
    using namespace std::chrono_literals;

    namespace
    {
        [[nodiscard]] bool StartsWith(const std::string& aText, std::string_view aStart)
        {
            return aText.compare(0, aStart.size(), aStart) == 0;
        }

        /// The bench and its wave, as the ESP32 runs them, with a controller that does what it's told
        struct Rig
        {
            static constexpr Millis STEP{5};

            Bench bench;
            MainsWave wave;
            BenchInputs inputs;
            BenchOutputs outputs;
            std::vector<std::uint8_t> signal; ///< Since the last Run
            double samplesDue = 0.0;
            bool isSsrOn = false;
            bool isPulsing = true;

            Rig()
            {
                inputs.coils.k2Hold = true;
                Run(100ms);
            }

            void Run(Millis aTime)
            {
                signal.clear();
                for (Millis time{0}; time < aTime; time += STEP)
                {
                    samplesDue += outputs.mainsFrequency * MainsWave::SAMPLES_PER_CYCLE * std::chrono::duration<double>(STEP).count();
                    for (; samplesDue >= 1.0; samplesDue -= 1.0)
                    {
                        signal.push_back(wave.Step(isSsrOn && !outputs.isControllerOff, outputs.wave));
                    }
                    inputs.wave = wave.GetCounts();
                    inputs.watchdogPulses = isPulsing ? 1U : 0U;
                    inputs.kilnReads = 1U;
                    inputs.caseReads = 1U;
                    outputs = bench.Update(STEP, inputs);
                }
            }

            std::string Do(std::initializer_list<std::string_view> someWords)
            {
                return bench.Execute(Words(someWords));
            }

            /// K2 and K1 closed, and the SSR on
            void Heat()
            {
                REQUIRE(Do({"button", "on"}) == "ok\n");
                inputs.coils.k1 = true;
                Run(300ms);
                isSsrOn = true;
                Run(50ms);
            }

            /// RMS amps, worked out from the signal as the controller will
            double GetAmps(double aMillivoltsPerAmp = 18.0) const
            {
                double sum = 0.0;
                for (const std::uint8_t sample : signal)
                {
                    const double volts = (sample - 128) * 3.3 / 255.0;
                    sum += volts * volts;
                }
                return std::sqrt(sum / static_cast<double>(signal.size())) * 1000.0 / aMillivoltsPerAmp;
            }
        };

        double DecodeProbe(std::uint32_t aFrame)
        {
            return static_cast<double>(static_cast<std::int32_t>(aFrame) >> 18) * 0.25;
        }
    }

    TEST_SUITE("Hardware simulator")
    {
        TEST_CASE("The thermocouple chips' 32 bits match the datasheet's examples")
        {
            // Held at the K type's limits, and the chip's own
            CHECK((EncodeMax31855(1600.0, 0.0, ChipState::Ok) >> 18U) == 0b01010100011000U);
            CHECK((EncodeMax31855(-300.0, 0.0, ChipState::Ok) >> 18U) == 0b11110011100000U);
            CHECK(((EncodeMax31855(0.0, 127.0, ChipState::Ok) >> 4U) & 0xFFFU) == 0b011111010000U);
            CHECK(((EncodeMax31855(0.0, -60.0, ChipState::Ok) >> 4U) & 0xFFFU) == 0b110010010000U);
            CHECK((EncodeMax31855(1000.0, 0.0, ChipState::Ok) >> 18U) == 0b00111110100000U);
            CHECK((EncodeMax31855(100.75, 0.0, ChipState::Ok) >> 18U) == 0b00000110010011U);
            CHECK((EncodeMax31855(25.0, 0.0, ChipState::Ok) >> 18U) == 0b00000001100100U);
            CHECK((EncodeMax31855(-0.25, 0.0, ChipState::Ok) >> 18U) == 0b11111111111111U);
            CHECK((EncodeMax31855(-1.0, 0.0, ChipState::Ok) >> 18U) == 0b11111111111100U);
            CHECK(((EncodeMax31855(0.0, 100.5625, ChipState::Ok) >> 4U) & 0xFFFU) == 0b011001001001U);
            CHECK(((EncodeMax31855(0.0, -20.0, ChipState::Ok) >> 4U) & 0xFFFU) == 0b111011000000U);
            CHECK((EncodeMax31855(25.0, 25.0, ChipState::Open) & 0x1000FU) == 0x10001U);
            CHECK((EncodeMax31855(25.0, 25.0, ChipState::ShortToGround) & 0x1000FU) == 0x10002U);
            CHECK((EncodeMax31855(25.0, 25.0, ChipState::ShortToSupply) & 0x1000FU) == 0x10004U);
            CHECK((EncodeMax31855(25.0, 25.0, ChipState::Ok) & 0x1000FU) == 0U);
            CHECK(EncodeMax31855(25.0, 25.0, ChipState::Dead) == 0U);
            CHECK(EncodeMax31855(25.0, 25.0, ChipState::Missing) == 0xFFFFFFFFU);
        }

        TEST_CASE("The current signal is whole half waves of the right size")
        {
            for (const char* frequency : {"50", "60"})
            {
                CAPTURE(frequency);
                Rig rig;
                rig.Do({"set", "mains", frequency});
                rig.Run(1s);
                CHECK(std::all_of(rig.signal.begin(), rig.signal.end(), [](std::uint8_t aSample) { return aSample == 128U; }));
                rig.Heat();
                rig.Run(1s);
                CHECK(rig.signal.size() == static_cast<std::size_t>(std::stoi(frequency)) * 128U);
                CHECK(rig.GetAmps() == doctest::Approx(30.0).epsilon(0.01));
                rig.Do({"set", "amps", "10"});
                rig.Run(100ms);
                rig.Run(1s);
                CHECK(rig.GetAmps() == doctest::Approx(10.0).epsilon(0.03));
            }
        }

        TEST_CASE("The SSR waits for the mains to cross zero")
        {
            WaveSettings settings;
            settings.peak = 100 * 256;
            settings.canConduct = true;
            for (std::uint32_t start = 0U; start < 128U; start += 7U)
            {
                CAPTURE(start);
                MainsWave wave;
                std::vector<int> heights;
                for (std::uint32_t i = 0U; i < 1024U; ++i)
                {
                    heights.push_back(wave.Step(i >= start && i < start + 256U, settings) - 128); // On for 2 cycles
                }
                CHECK(wave.GetCounts().conducting == 256U);
                CHECK(wave.GetCounts().lastOn == 256U);
                const auto first = std::find_if(heights.begin(), heights.end(), [](int aHeight) { return aHeight != 0; }) - heights.begin();
                CHECK(first <= start + 65U);
                CHECK(first % 64 == 1); // The wave is still zero at the crossing itself
                int sum = 0;
                for (const int height : heights)
                {
                    sum += height;
                }
                CHECK(std::abs(sum) <= 4); // As much one way as the other
            }
        }

        TEST_CASE("The SSR's delay, and a contactor opening part way through a wave")
        {
            WaveSettings settings;
            settings.peak = 100 * 256;
            settings.canConduct = true;
            settings.ssrDelay = 1000U;
            MainsWave wave;
            std::uint32_t delay = 0U;
            while (wave.GetCounts().conducting == 0U)
            {
                (void)wave.Step(true, settings);
                ++delay;
            }
            CHECK(delay == 1025U); // The next crossing after 1000
            for (int i = 0; i < 31; ++i)
            {
                (void)wave.Step(true, settings);
            }
            settings.canConduct = false;
            CHECK(wave.Step(true, settings) == 128U);
            settings.canConduct = true;
            CHECK(wave.Step(true, settings) == 128U); // Not until the next crossing
        }

        TEST_CASE("It heats, and the controller reads the temperature")
        {
            Rig rig;
            rig.Heat();
            rig.Run(20s);
            CHECK(DecodeProbe(rig.outputs.kilnFrame) == doctest::Approx(30.0).epsilon(0.03));
            CHECK(DecodeProbe(rig.outputs.caseFrame) == doctest::Approx(20.25));
            CHECK(rig.Do({"set", "speed", "100"}) == "ok\n");
            rig.Run(10s);
            CHECK(DecodeProbe(rig.outputs.kilnFrame) > 400.0);
        }

        TEST_CASE("K2 needs ON, and any break in its coil circuit drops it until ON is pressed again")
        {
            Rig rig;
            CHECK_FALSE(rig.outputs.isK2FeedbackClosed);
            const auto expectDrop = [&rig](auto aBreak, auto aRepair)
            {
                REQUIRE(rig.Do({"button", "on"}) == "ok\n");
                rig.Run(100ms);
                CHECK(rig.outputs.isK2FeedbackClosed);
                aBreak();
                rig.Run(100ms);
                CHECK_FALSE(rig.outputs.isK2FeedbackClosed);
                CHECK(StartsWith(rig.Do({"button", "on"}), "K2 can't close: "));
                rig.Run(300ms); // Until ON is let go
                aRepair();
                rig.Run(100ms);
                CHECK_FALSE(rig.outputs.isK2FeedbackClosed);
            };
            expectDrop([&rig] { rig.Do({"estop", "pressed"}); }, [&rig] { rig.Do({"estop", "released"}); });
            expectDrop([&rig] { rig.Do({"thermal", "open"}); }, [&rig] { rig.Do({"thermal", "closed"}); });
            expectDrop([&rig] { rig.inputs.coils.k2Hold = false; }, [&rig] { rig.inputs.coils.k2Hold = true; });
            rig.Do({"button", "on"});
            rig.Run(100ms);
            rig.Do({"button", "off"});
            rig.Run(100ms);
            CHECK_FALSE(rig.outputs.isK2FeedbackClosed);
        }

        TEST_CASE("A controller that stops pulsing the watchdog loses K2, until RESET")
        {
            Rig rig;
            rig.Heat();
            rig.isPulsing = false;
            rig.Run(7700ms);
            CHECK(rig.outputs.isK2FeedbackClosed);
            rig.Run(300ms);
            CHECK(rig.outputs.isWatchdogTripped);
            CHECK_FALSE(rig.outputs.isK2FeedbackClosed);
            rig.isPulsing = true;
            rig.Run(1s);
            CHECK(rig.outputs.isWatchdogTripped);
            rig.Do({"button", "reset"});
            rig.Run(100ms);
            CHECK(rig.outputs.isControllerOff);
            rig.Run(300ms);
            CHECK_FALSE(rig.outputs.isControllerOff);
            CHECK_FALSE(rig.outputs.isWatchdogTripped);
            CHECK(rig.Do({"button", "on"}) == "ok\n");

            // For stopping in a debugger
            rig.Do({"watchdog", "off"});
            rig.isPulsing = false;
            rig.Run(20s);
            CHECK(rig.outputs.isK2FeedbackClosed);
        }

        TEST_CASE("The lid cuts K1, and each lid fault reads as it should")
        {
            Rig rig;
            rig.Heat();
            rig.Do({"lid", "open"});
            rig.Run(300ms);
            CHECK_FALSE(rig.outputs.isLidClosed);
            CHECK_FALSE(rig.outputs.isK1FeedbackClosed);
            CHECK(rig.Do({"status"}).find("WARNING") == std::string::npos); // The controller can't prevent it
            rig.Do({"lid", "closed"});
            rig.Do({"fault", "lid-wire", "on"});
            rig.Run(300ms);
            CHECK_FALSE(rig.outputs.isLidClosed);
            CHECK(rig.outputs.isK1FeedbackClosed);
            rig.Do({"normal"});
            rig.Do({"fault", "lid-contacts", "on"});
            rig.Run(300ms);
            CHECK(rig.outputs.isLidClosed);
            CHECK_FALSE(rig.outputs.isK1FeedbackClosed);
        }

        TEST_CASE("Broken parts give the current and feedback that they would on the furnace")
        {
            Rig rig;
            rig.Heat();
            const auto getAmps = [&rig]
            {
                rig.Run(300ms);
                rig.Run(500ms);
                return rig.GetAmps();
            };
            rig.Do({"fault", "element", "on"});
            CHECK(getAmps() == 0.0);
            rig.Do({"normal"});
            CHECK(getAmps() == doctest::Approx(30.0).epsilon(0.01));
            rig.Do({"fault", "ssr-stuck-off", "on"});
            CHECK(getAmps() == 0.0);
            rig.Do({"normal"});
            rig.Do({"fault", "current-sensor", "on"});
            CHECK(getAmps() == 0.0);
            rig.Do({"normal"});
            rig.isSsrOn = false;
            CHECK(getAmps() == 0.0);
            rig.Do({"fault", "ssr-stuck-on", "on"});
            CHECK(getAmps() == doctest::Approx(30.0).epsilon(0.01));
            rig.inputs.coils.k1 = false;
            CHECK(getAmps() == 0.0);
            rig.Do({"fault", "k1-stuck-closed", "on"});
            CHECK(getAmps() == doctest::Approx(30.0).epsilon(0.01));
            CHECK(rig.outputs.isK1FeedbackClosed);
            rig.Do({"fault", "k1-feedback", "on"});
            (void)getAmps();
            CHECK_FALSE(rig.outputs.isK1FeedbackClosed);
        }

        TEST_CASE("The signal can go past what the controller can measure, but never past its supply")
        {
            Rig rig;
            rig.Heat();
            CHECK(rig.Do({"set", "ct", "100"}) == "ok\n");
            rig.Run(100ms);
            rig.Run(500ms);
            CHECK(*std::max_element(rig.signal.begin(), rig.signal.end()) == 255U);
            CHECK(*std::min_element(rig.signal.begin(), rig.signal.end()) == 0U);
            rig.Do({"normal"});
            rig.isSsrOn = false;
            rig.Do({"set", "ct-middle", "0.5"}); // As if its bias had failed
            rig.Run(100ms);
            rig.Run(100ms);
            CHECK(rig.signal.back() == 39U);
        }

        TEST_CASE("Status and events say what the controller is doing")
        {
            Rig rig;
            rig.Do({"watch", "on"});
            rig.Heat();
            const std::string events = rig.bench.TakeEvents();
            CHECK(events.find("K1 coil on") != std::string::npos);
            CHECK(events.find("K1 closed") != std::string::npos);
            CHECK(events.find("K2 closed") != std::string::npos);
            CHECK(events.find("SSR started") != std::string::npos);
            CHECK(events.find("WARNING") == std::string::npos);
            CHECK(rig.bench.TakeEvents().empty());

            // 40% in 100 ms windows
            for (int i = 0; i < 150; ++i)
            {
                rig.isSsrOn = true;
                rig.Run(40ms);
                rig.isSsrOn = false;
                rig.Run(60ms);
            }
            CHECK(rig.bench.TakeEvents().empty()); // Only "watch all" shows each switch
            const std::string status = rig.Do({"status"});
            CAPTURE(status);
            CHECK(status.find("39.9% on, 19.9 switches/s") != std::string::npos); // The pin is sampled, so not quite 40
            CHECK(status.find("Last pulse  40.") != std::string::npos);

            rig.isSsrOn = true;
            rig.Run(50ms);
            rig.inputs.coils.k1 = false;
            rig.Run(300ms);
            CHECK(rig.bench.TakeEvents().find("WARNING: K1 moved while the SSR was on") != std::string::npos);
            CHECK(rig.Do({"status"}).find("K1 moved 1 times") != std::string::npos);
        }

        TEST_CASE("Cutting the power switches everything off, and the kiln keeps its heat")
        {
            Rig rig;
            rig.Do({"kiln", "500"});
            rig.Heat();
            rig.Do({"power", "off"});
            rig.Run(1s);
            CHECK(rig.outputs.isControllerOff);
            CHECK_FALSE(rig.outputs.isK2FeedbackClosed);
            CHECK_FALSE(rig.outputs.isK1FeedbackClosed);
            CHECK(rig.bench.GetModel().GetKilnTemp() > 495.0);
            rig.Do({"power", "on"});
            rig.Run(1s);
            CHECK_FALSE(rig.outputs.isControllerOff);
            CHECK_FALSE(rig.outputs.isK2FeedbackClosed);
        }

        TEST_CASE("Mistakes are explained, and change nothing")
        {
            Rig rig;
            CHECK(StartsWith(rig.Do({"kiln"}), "error: use kiln "));
            CHECK(StartsWith(rig.Do({"kiln", "hot"}), "error: "));
            CHECK(StartsWith(rig.Do({"kiln", "nan"}), "error: "));
            CHECK(StartsWith(rig.Do({"fault", "nothing", "on"}), "error: "));
            CHECK(rig.Do({"set", "voltage", "500"}) == "error: voltage goes from 50 to 150\n");
            CHECK(StartsWith(rig.Do({"set", "nothing", "5"}), "error: use set "));
            CHECK(StartsWith(rig.Do({"lid", "ajar"}), "error: use lid "));
            CHECK(rig.Do({"dance"}) == "error: unknown command\n");
            CHECK(rig.Do({}).empty());
            CHECK(rig.bench.GetModel().GetKilnTemp() == doctest::Approx(20.0));
        }

        TEST_CASE("Every listed command and condition is recognised")
        {
            for (const ConsoleCommand& command : Bench::GetCommands())
            {
                CAPTURE(command.name);
                Rig rig;
                CHECK(rig.Do({command.name}) != "error: unknown command\n");
            }
            Rig rig;
            for (const ConditionLimits& condition : CONDITIONS)
            {
                CHECK(rig.Do({"set"}).find(condition.name) != std::string::npos);
            }
        }

        TEST_CASE("The front panel's knob and buttons")
        {
            namespace Panel = HeatTreatFurnace::Panel;
            Rig rig;
            Panel::PanelInput input;
            const auto use = [&](Millis aTime) {
                for (Millis time{0}; time < aTime; time += Rig::STEP)
                {
                    rig.Run(Rig::STEP);
                    const PanelContacts& contacts = rig.outputs.panel;
                    HeatTreatFurnace::Panel::PanelContacts seen;
                    seen.start = contacts.start;
                    seen.stop = contacts.stop;
                    seen.knob = contacts.knob;
                    seen.encoderA = contacts.encoderA;
                    seen.encoderB = contacts.encoderB;
                    input.Sample(seen, Rig::STEP);
                }
                return input.Take();
            };
            use(100ms);

            CHECK(rig.Do({"panel", "right", "4"}) == "ok\n");
            CHECK(use(600ms).clicksRight == 4U);
            CHECK(rig.Do({"panel", "left"}) == "ok\n");
            Panel::PanelEvents events = use(200ms);
            CHECK(events.clicksLeft == 1U);
            CHECK(events.clicksRight == 0U);

            CHECK(rig.Do({"panel", "press"}) == "ok\n");
            CHECK(use(200ms).isKnobPressed);
            CHECK(rig.Do({"panel", "start"}) == "ok\n");
            CHECK(use(200ms).isStartPressed);
            CHECK(rig.Do({"panel", "stop", "hold"}) == "ok\n");
            CHECK(use(200ms).isStopPressed);
            CHECK(rig.Do({"panel", "start"}) == "ok\n");
            CHECK_FALSE(use(200ms).isStartPressed); // STOP is still held
            CHECK(rig.Do({"normal"}) == "ok\n");
            events = use(200ms);
            CHECK_FALSE(rig.outputs.panel.stop);

            for (const char* mistake : {"up", "", "start now"})
            {
                CHECK(StartsWith(rig.Do({"panel", mistake}), "error: use panel"));
            }
            CHECK(StartsWith(rig.Do({"panel", "right", "0"}), "error: "));
            CHECK(StartsWith(rig.Do({"panel", "start", "now"}), "error: "));
        }
    }
}
