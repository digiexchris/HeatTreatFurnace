#include <doctest/doctest.h>

#include "FurnaceBench/Bench.hpp"
#include "Panel/PanelInput.hpp"
#include "Sensors/ThermocoupleChips.hpp"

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
            using namespace HeatTreatFurnace::Sensors;
            const auto byte = [aFrame](unsigned aShift) { return static_cast<std::uint8_t>(aFrame >> aShift); };
            return DecodeMax31855(Max31855Data{{byte(24U), byte(16U), byte(8U), byte(0U)}}, ThermocoupleType::K).temp;
        }
    }

    TEST_SUITE("Hardware simulator")
    {
        TEST_CASE("The thermocouple chips' 32 bits match the datasheet's examples")
        {
            // Held at the most each part can hold
            CHECK((EncodeMax31855(1600.0, 0.0, ChipState::Ok) >> 18U) == 0b01100100000000U);
            CHECK((EncodeMax31855(3000.0, 0.0, ChipState::Ok) >> 18U) == 0b01111111111111U);
            CHECK((EncodeMax31855(-3000.0, 0.0, ChipState::Ok) >> 18U) == 0b10000000000000U);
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
            CHECK(DecodeProbe(rig.outputs.kilnChip.frame) == doctest::Approx(30.0).epsilon(0.03));
            CHECK(DecodeProbe(rig.outputs.caseChip.frame) == doctest::Approx(20.25).epsilon(0.01));
            CHECK(rig.Do({"set", "speed", "100"}) == "ok\n");
            rig.Run(10s);
            CHECK(DecodeProbe(rig.outputs.kilnChip.frame) > 400.0);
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

        TEST_CASE("Status shows everything, and each fault")
        {
            Rig rig;
            rig.Heat();
            rig.Run(20s);
            CHECK(rig.Do({"status"}) ==
                "From the controller, over the last 9 s\n"
                "  SSR         on   100.0% on, 0.0 switches/s\n"
                "  Last pulse  0.0 ms on, last gap 399.9 ms\n"
                "  K1 coil     on\n"
                "  K2          enabled\n"
                "  Watchdog    200.1 pulses/s\n"
                "  Reads       kiln 200.1/s, case 200.1/s\n"
                "Furnace\n"
                "  Kiln        30.0 C, max31855 type k, sensor ok\n"
                "  Kiln probe  30.0 C\n"
                "  Case        20.3 C, max31855 type k, sensor ok\n"
                "  Current     30.0 A while on, flowing 100.0% of the time\n"
                "  K1          closed\n"
                "  K2          closed\n"
                "  Lid         closed\n"
                "  Watchdog    ok\n"
                "  E-stop      released\n"
                "  Case switch closed\n");

            rig.isSsrOn = false;
            rig.inputs.coils = Coils{};
            rig.Do({"kiln", "hold", "600"});
            rig.Do({"case", "50"});
            rig.Do({"sensor", "kiln", "open"});
            rig.Do({"sensor", "case", "dead"});
            rig.Do({"lid", "open"});
            rig.Do({"estop", "pressed"});
            rig.Do({"thermal", "open"});
            rig.Do({"fault", "ssr-stuck-on", "on"});
            rig.Do({"fault", "lid-wire", "on"});
            rig.isPulsing = false;
            rig.Run(20s);
            CHECK(rig.Do({"status"}) ==
                "From the controller, over the last 9 s\n"
                "  SSR         off  0.0% on, 0.0 switches/s\n"
                "  Last pulse  20050.0 ms on, last gap 399.9 ms\n"
                "  K1 coil     off\n"
                "  K2          tripped\n"
                "  Watchdog    0.0 pulses/s\n"
                "  Reads       kiln 200.1/s, case 200.1/s\n"
                "Furnace\n"
                "  Kiln        600.0 C held, max31855 type k, sensor open\n"
                "  Kiln probe  600.0 C\n"
                "  Case        50.0 C held, max31855 type k, sensor dead\n"
                "  Current     29.4 A while on, flowing 0.0% of the time\n"
                "  K1          open\n"
                "  K2          open\n"
                "  Lid         OPEN\n"
                "  Watchdog    TRIPPED: use button reset\n"
                "  E-stop      PRESSED\n"
                "  Case switch OPEN\n"
                "  Fault       ssr-stuck-on\n"
                "  Fault       lid-wire\n");
            rig.Do({"watchdog", "off"});
            rig.Do({"button", "reset"});
            CHECK(rig.Do({"status"}).find("  Watchdog    switched off\n") != std::string::npos);
            rig.Do({"power", "off"});
            CHECK(StartsWith(rig.Do({"status"}), "From the controller (its power is off), over the last "));
        }

        TEST_CASE("Watching shows each change once, with its time")
        {
            Rig rig;
            rig.Do({"button", "on"});
            rig.Run(100ms);
            CHECK(rig.bench.TakeEvents().empty()); // Off until asked for
            CHECK(rig.Do({"watch", "all"}) == "ok\n");
            rig.inputs.coils.k1 = true;
            rig.Run(200ms);
            rig.isSsrOn = true;
            rig.Run(50ms);
            rig.isSsrOn = false;
            rig.Run(2100ms);
            rig.inputs.coils.k1 = false;
            rig.Run(200ms);
            rig.Do({"lid", "open"});
            rig.Run(10ms);
            rig.Do({"lid", "closed"});
            rig.inputs.coils.k2Hold = false;
            rig.Run(100ms);
            rig.inputs.coils.k2Hold = true;
            rig.isPulsing = false;
            rig.Run(9s);
            rig.isPulsing = true;
            rig.Run(10ms);
            CHECK(rig.bench.TakeEvents() ==
                "[0.205] K1 coil on\n"
                "[0.305] K1 closed\n"
                "[0.405] SSR on\n"
                "[0.405] SSR started\n"
                "[0.455] SSR off\n"
                "[2.455] SSR has stayed off for 2 s\n"
                "[2.555] K1 coil off\n"
                "[2.655] K1 opened\n"
                "[2.755] Lid switch opened\n"
                "[2.765] K2 tripped by the controller\n"
                "[2.765] Lid switch closed\n"
                "[2.815] K2 opened\n"
                "[2.865] K2 enabled\n"
                "[3.860] Watchdog pulses stopped\n"
                "[10.655] Watchdog latch TRIPPED: press RESET\n"
                "[11.865] Watchdog pulses started\n");
            rig.Do({"button", "reset"});
            rig.Run(400ms);
            CHECK(rig.bench.TakeEvents() ==
                "[11.875] K2 tripped by the controller\n"
                "[11.875] Watchdog latch cleared\n"
                "[12.170] K2 enabled\n"
                "[12.170] Watchdog pulses started\n"
                "[12.170] Kiln thermocouple reads started\n"
                "[12.170] Case thermocouple reads started\n");
            rig.Do({"watch", "off"});
            rig.inputs.coils.k1 = true;
            rig.Run(1s);
            CHECK(rig.bench.TakeEvents().empty());
            CHECK(StartsWith(rig.Do({"watch", "maybe"}), "error: use watch on|all|off"));
        }

        TEST_CASE("Watching doesn't use up the memory if nobody reads it")
        {
            Rig rig;
            rig.Do({"watch", "all"});
            for (int i = 0; i < 3000; ++i)
            {
                rig.isSsrOn = !rig.isSsrOn;
                rig.Run(5ms);
            }
            const std::size_t size = rig.bench.TakeEvents().size();
            CHECK(size > 1000U);
            CHECK(size < 10000U);
        }

        TEST_CASE("ON says everything that keeps K2 open")
        {
            Rig rig;
            rig.isPulsing = false;
            rig.Run(9s);
            rig.Do({"estop", "pressed"});
            rig.Do({"thermal", "open"});
            rig.inputs.coils.k2Hold = false;
            rig.Run(10ms);
            CHECK(rig.Do({"button", "on"}) == "K2 can't close: the controller is holding it open, the watchdog latch has tripped, the E-stop is pressed, the case switch is open\n");
            CHECK(StartsWith(rig.Do({"button", "stop"}), "error: use button on|off|reset"));
        }

        TEST_CASE("Each command's arguments and limits")
        {
            Rig rig;
            for (const char* temp : {"-200", "1350", "0"})
            {
                CHECK(rig.Do({"kiln", temp}) == "ok\n");
                CHECK(rig.bench.GetModel().GetKilnTemp() == std::stod(temp));
                CHECK_FALSE(rig.bench.GetModel().IsKilnHeld());
                CHECK(rig.Do({"case", temp}) == "ok\n");
                CHECK(rig.bench.GetModel().GetCaseTemp() == std::stod(temp));
            }
            CHECK(rig.Do({"kiln", "hold", "300"}) == "ok\n");
            CHECK(rig.bench.GetModel().IsKilnHeld());
            CHECK(rig.Do({"kiln", "auto"}) == "ok\n");
            CHECK_FALSE(rig.bench.GetModel().IsKilnHeld());
            CHECK(rig.Do({"case", "auto"}) == "ok\n");
            CHECK_FALSE(rig.bench.GetModel().IsCaseHeld());

            const auto refuse = [&rig](std::initializer_list<std::string_view> someWords, const char* anAnswer)
            {
                const std::string status = rig.Do({"status"});
                const std::string set = rig.Do({"set"});
                CHECK(rig.Do(someWords) == anAnswer);
                CHECK(rig.Do({"status"}) == status);
                CHECK(rig.Do({"set"}) == set);
            };
            for (const char* temp : {"-200.1", "1350.1", "20C", "", "inf"})
            {
                refuse({"kiln", temp}, "error: use kiln <C> | hold <C> | auto\n");
                refuse({"case", temp}, "error: use case <C> | auto\n");
            }
            refuse({"kiln", "keep", "300"}, "error: use kiln <C> | hold <C> | auto\n");
            refuse({"kiln", "hold", "300", "now"}, "error: use kiln <C> | hold <C> | auto\n");
            refuse({"sensor", "kiln"}, "error: use sensor kiln|case ok|open|gnd|vcc|dead|missing|dip\n");
            refuse({"sensor", "room", "ok"}, "error: use sensor kiln|case ok|open|gnd|vcc|dead|missing|dip\n");
            refuse({"sensor", "kiln", "broken"}, "error: use sensor kiln|case ok|open|gnd|vcc|dead|missing|dip\n");
            refuse({"fault", "element"}, "error: use fault <name> on|off\n");
            refuse({"fault", "element", "maybe"}, "error: use fault <name> on|off\n");
            refuse({"fault", "element", "on", "now"}, "error: use fault <name> on|off\n");
            refuse({"power", "maybe"}, "error: use power on|off\n");
            refuse({"estop", "on"}, "error: use estop pressed|released\n");
            refuse({"thermal", "hot"}, "error: use thermal open|closed\n");
            refuse({"watchdog", "0.09"}, "error: use watchdog on|off|<seconds>\n");
            refuse({"watchdog", "100.1"}, "error: use watchdog on|off|<seconds>\n");
            refuse({"status", "now"}, "error: use status \n");
            refuse({"normal", "now"}, "error: use normal \n");
            refuse({"lid", "open", "now"}, "error: use lid open|closed\n");
            refuse({"set", "amps"}, "error: use set <name> <value>\n");
            refuse({"set", "ct", "0.09"}, "error: ct goes from 0.1 to 1000\n");
            refuse({"set", "ct", "1001"}, "error: ct goes from 0.1 to 1000\n");
            refuse({"set", "ct-middle", "3.4"}, "error: ct-middle goes from 0 to 3.3\n");
            refuse({"set", "ct-middle", "-0.1"}, "error: ct-middle goes from 0 to 3.3\n");
            refuse({"panel", "right", "101"}, "error: use panel start|stop|press [hold|release] | left|right [clicks]\n");
            refuse({"panel", "right", "2", "now"}, "error: use panel start|stop|press [hold|release] | left|right [clicks]\n");
            refuse({"panel", "start", "hold", "now"}, "error: use panel start|stop|press [hold|release] | left|right [clicks]\n");
        }

        TEST_CASE("Listing the settings and faults, and putting everything back to normal")
        {
            Rig rig;
            const std::string settings = rig.Do({"set"});
            const std::string faults = rig.Do({"fault"});
            CHECK(settings ==
                "  room           20       Room temperature in C, -30 to 60\n"
                "  voltage        100      Line voltage, % of normal, 50 to 150\n"
                "  wear           0        Element wear, % less current, 0 to 90\n"
                "  heater         100      Heater power, % of normal, 5 to 500\n"
                "  heat-capacity  100      Heat needed to warm up, % of normal, 5 to 1000\n"
                "  ssr-delay      0        SSR switching time in ms, 0 to 1000\n"
                "  k1-delay       100      K1 switching time in ms, 0 to 5000\n"
                "  k2-delay       50       K2 switching time in ms, 0 to 5000\n"
                "  amps           30       Element current when new and cold, 0 to 200\n"
                "  speed          1        Heat and cool this many times faster, 1 to 100\n"
                "  mains          60       Mains frequency in Hz, 50 to 60\n"
                "  ct             18       Current sensor signal in mV per amp, 0.1 to 1000\n"
                "  ct-middle      1.65     Current sensor signal at no current, in V, 0 to 3.3\n");
            CHECK(std::count(faults.begin(), faults.end(), '\n') == 14);
            CHECK(faults.find("ON") == std::string::npos);
            CHECK(StartsWith(faults, "  ssr-stuck-on        off\n"));

            std::vector<std::string> names;
            for (std::size_t start = 0U; start < faults.size(); start = faults.find('\n', start) + 1U)
            {
                names.push_back(faults.substr(start + 2U, faults.find(' ', start + 2U) - start - 2U));
            }
            std::string all = faults;
            for (const std::string& name : names)
            {
                CAPTURE(name);
                CHECK(rig.Do({"fault", name, "on"}) == "ok\n");
                const std::size_t line = all.find("  " + name + " ") + 22U;
                all.replace(line, 3U, "ON");
                CHECK(rig.Do({"fault"}) == all);
            }
            for (const ConditionLimits& condition : CONDITIONS)
            {
                rig.Do({"set", condition.name, std::to_string(condition.lowest)});
                rig.Do({"set", condition.name, std::to_string(condition.highest)});
            }
            rig.Do({"set", "ct", "1000"});
            rig.Do({"set", "ct-middle", "0"});
            rig.Do({"kiln", "hold", "500"});
            rig.Do({"case", "60"});
            rig.Do({"sensor", "kiln", "open"});
            rig.Do({"sensor", "case", "vcc"});
            rig.Do({"lid", "open"});
            rig.Do({"estop", "pressed"});
            rig.Do({"thermal", "open"});
            rig.Do({"panel", "press", "hold"});
            CHECK(rig.Do({"set"}) != settings);
            CHECK(rig.Do({"normal"}) == "ok\n");
            CHECK(rig.Do({"set"}) == settings);
            CHECK(rig.Do({"fault"}) == faults);
            rig.Run(10ms);
            const FurnaceModel& model = rig.bench.GetModel();
            CHECK(model.GetKilnTemp() == doctest::Approx(500.0).epsilon(0.001));
            CHECK_FALSE(model.IsKilnHeld());
            CHECK_FALSE(model.IsCaseHeld());
            CHECK_FALSE(model.IsLidOpen());
            CHECK_FALSE(model.IsEstopPressed());
            CHECK_FALSE(model.IsCaseSwitchOpen());
            CHECK_FALSE(rig.outputs.panel.knob);
            const std::string status = rig.Do({"status"});
            CHECK(status.find("  Kiln        500.0 C, max31855 type k, sensor ok\n") != std::string::npos);
            CHECK(status.find("  Case        34.4 C, max31855 type k, sensor ok\n") != std::string::npos);
        }

        TEST_CASE("A broken sensor sends its own fault")
        {
            Rig rig;
            rig.Do({"sensor", "case", "gnd"});
            rig.Run(5ms);
            CHECK((rig.outputs.caseChip.frame & 0x7U) == 2U);
            CHECK((rig.outputs.kilnChip.frame & 0x7U) == 0U);
            rig.Do({"sensor", "kiln", "vcc"});
            rig.Do({"sensor", "case", "missing"});
            rig.Run(5ms);
            CHECK((rig.outputs.kilnChip.frame & 0x7U) == 4U);
            CHECK(rig.outputs.caseChip.frame == 0xFFFFFFFFU);
        }

        TEST_CASE("The watchdog's time can be set, and is kept while it's off")
        {
            Rig rig;
            const auto getTime = [&rig]
            {
                rig.isPulsing = true;
                rig.Do({"button", "reset"});
                rig.Run(300ms);
                rig.isPulsing = false;
                Millis time{0};
                while (!rig.outputs.isWatchdogTripped && time < 20s)
                {
                    rig.Run(Rig::STEP);
                    time += Rig::STEP;
                }
                return time;
            };
            // The step in which it was last pulsed counts too
            const auto isNear = [](Millis aTime, Millis anExpected) { return aTime == anExpected || aTime == anExpected - Rig::STEP; };
            CHECK(isNear(getTime(), 7800ms));
            CHECK(rig.Do({"watchdog", "0.5"}) == "ok\n");
            CHECK(isNear(getTime(), 500ms));
            CHECK(rig.Do({"watchdog", "off"}) == "ok\n");
            CHECK(getTime() == 20s);
            CHECK(rig.Do({"watchdog", "on"}) == "ok\n");
            CHECK(isNear(getTime(), 500ms));
            CHECK(rig.Do({"watchdog", "0.1"}) == "ok\n");
            CHECK(isNear(getTime(), 100ms));
        }

        TEST_CASE("How long a press, a click, and RESET last")
        {
            Rig rig;
            const auto count = [&rig](auto aGet)
            {
                Millis time{0};
                for (int i = 0; i < 200; ++i)
                {
                    rig.Run(Rig::STEP);
                    time += aGet(rig.outputs) ? Rig::STEP : Millis{0};
                }
                return time;
            };
            rig.Do({"panel", "press"});
            CHECK(count([](const BenchOutputs& someOutputs) { return someOutputs.panel.knob; }) == 100ms);
            rig.Do({"panel", "right", "2"});
            CHECK(count([](const BenchOutputs& someOutputs) { return someOutputs.panel.encoderA; }) == 40ms);
            rig.Do({"button", "reset"}); // From the middle of the first step
            CHECK(count([](const BenchOutputs& someOutputs) { return someOutputs.isControllerOff; }) == 300ms - Rig::STEP);
            CHECK(rig.Do({"panel", "start", "hold"}) == "ok\n");
            CHECK(rig.Do({"panel", "start"}) == "ok, but it's already held\n");
            CHECK(count([](const BenchOutputs& someOutputs) { return someOutputs.panel.start; }) == 1s);
            CHECK(rig.Do({"panel", "start", "release"}) == "ok\n");
            CHECK(count([](const BenchOutputs& someOutputs) { return someOutputs.panel.start; }) == 0s);
        }

        TEST_CASE("RESET and a power cut start the counts again")
        {
            for (const std::initializer_list<std::string_view>& words : {std::initializer_list<std::string_view>{"button", "reset"}, {"power", "on"}})
            {
                Rig rig;
                rig.Heat();
                rig.inputs.coils.k1 = false;
                rig.Run(300ms);
                REQUIRE(rig.Do({"status"}).find("WARNING") != std::string::npos);
                rig.isSsrOn = false;
                CHECK(rig.Do(words) == "ok\n");
                const std::string status = rig.Do({"status"});
                CHECK(status.find("WARNING") == std::string::npos);
                CHECK(status.find("  Watchdog    0.0 pulses/s\n") != std::string::npos);
            }
        }

        TEST_CASE("A slow SSR passes current later, by the time that was set")
        {
            Rig rig;
            rig.Do({"set", "ssr-delay", "50"});
            rig.Do({"button", "on"});
            rig.inputs.coils.k1 = true;
            rig.Run(300ms);
            rig.isSsrOn = true;
            rig.Run(200ms);
            const auto first = std::find_if(rig.signal.begin(), rig.signal.end(), [](std::uint8_t aSample) { return aSample != 128U; });
            const double ms = static_cast<double>(first - rig.signal.begin()) * 1000.0 / (60.0 * MainsWave::SAMPLES_PER_CYCLE);
            CHECK(ms >= 50.0);
            CHECK(ms <= 59.0); // Up to half a cycle until the next crossing
        }

        TEST_CASE("Pressing another button lets go of the last one")
        {
            Rig rig;
            rig.Do({"panel", "stop"});
            rig.Run(5ms);
            CHECK(rig.outputs.panel.stop);
            rig.Do({"panel", "start"});
            rig.Run(5ms);
            CHECK(rig.outputs.panel.start);
            CHECK_FALSE(rig.outputs.panel.stop);
        }
    }
}
