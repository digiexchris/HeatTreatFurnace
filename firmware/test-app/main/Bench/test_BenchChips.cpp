#include <doctest/doctest.h>

#include "FurnaceBench/Bench.hpp"
#include "Sensors/Thermocouple.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>

namespace FurnaceBench::Test
{
    using namespace std::chrono_literals;
    using namespace HeatTreatFurnace::Sensors;
    using HeatTreatFurnace::Control::SensorError;

    namespace
    {
        constexpr Millis CYCLE{100};

        /// The controller's driver, reading a simulated chip as it does over the hardware simulator's wires: each answer is
        /// from just after the transfer before
        class Wires : public ISpiDevice
        {
        public:
            Wires()
            {
                Refresh();
            }

            void Refresh()
            {
                registers.SetInputs(chip.inputs);
                answer = registers.GetAnswer();
                frame = chip.frame;
            }

            bool SetMode(std::uint8_t aMode) override
            {
                mode = aMode;
                return true;
            }

            bool Transfer(etl::span<const std::uint8_t> someOutput, etl::span<std::uint8_t> anInput) override
            {
                const bool isMax31856 = chip.chip == SensorChip::Max31856;
                for (std::size_t i = 0U; i < anInput.size(); ++i)
                {
                    const std::uint8_t byte = i < 4U ? static_cast<std::uint8_t>(frame >> (24U - i * 8U)) : std::uint8_t{0U};
                    anInput[i] = isMax31856 ? answer.at(i) : byte;
                }
                if (isMax31856)
                {
                    registers.Receive(someOutput.data(), someOutput.size());
                }
                Refresh();
                return true;
            }

            ChipOutputs chip;
            Max31856 registers;
            std::array<std::uint8_t, Max31856::REGISTERS + 1U> answer{};
            std::uint32_t frame = 0U;
            int mode = -1;
        };

        struct Rig
        {
            Bench bench;
            Wires kiln;
            Wires chipCase;
            Thermocouple kilnSensor{kiln};
            Thermocouple caseSensor{chipCase};

            Rig()
            {
                Run(CYCLE);
            }

            void Configure(SensorChip aChip, ThermocoupleType aType)
            {
                SensorConfig config;
                config.chip = aChip;
                config.type = aType;
                kilnSensor.Configure(config);
            }

            void Run(Millis aTime)
            {
                for (Millis time{0}; time < aTime; time += CYCLE)
                {
                    const BenchOutputs outputs = bench.Update(CYCLE, BenchInputs{});
                    kiln.chip = outputs.kilnChip;
                    chipCase.chip = outputs.caseChip;
                    kilnSensor.Update(CYCLE);
                    caseSensor.Update(CYCLE);
                }
            }

            std::string Do(std::initializer_list<std::string_view> someWords)
            {
                return bench.Execute(Words(someWords));
            }
        };

        struct TypeName
        {
            const char* name;
            ThermocoupleType type;
            const char* temp; ///< Within the range of both chips
        };

        constexpr TypeName TYPES[] = {{"k", ThermocoupleType::K, "1100"}, {"j", ThermocoupleType::J, "700"}, {"n", ThermocoupleType::N, "1100"},
                                      {"r", ThermocoupleType::R, "1300"}, {"s", ThermocoupleType::S, "1300"}, {"t", ThermocoupleType::T, "350"},
                                      {"e", ThermocoupleType::E, "800"}, {"b", ThermocoupleType::B, "1300"}};
    }

    TEST_SUITE("Hardware simulator's thermocouple chips")
    {
        TEST_CASE("The driver reads the right temperature from either chip, with every type")
        {
            for (const TypeName& type : TYPES)
            {
                for (const bool isMax31856 : {false, true})
                {
                    if (type.type == ThermocoupleType::B && !isMax31856)
                    {
                        continue;
                    }
                    CAPTURE(type.name);
                    CAPTURE(isMax31856);
                    Rig rig;
                    REQUIRE(rig.Do({"chip", "kiln", isMax31856 ? "max31856" : "max31855", type.name}) == "ok\n");
                    REQUIRE(rig.Do({"kiln", "hold", type.temp}) == "ok\n");
                    rig.Configure(isMax31856 ? SensorChip::Max31856 : SensorChip::Max31855, type.type);
                    rig.Run(2s);
                    CHECK(rig.kiln.mode == (isMax31856 ? 1 : 0));
                    CHECK(rig.kilnSensor.IsValid());
                    CHECK(rig.kilnSensor.GetAge() == 0ms);
                    CHECK(std::fabs(rig.kilnSensor.GetTemp() - std::stof(type.temp)) < 0.6F); // Each step of a MAX31855 is 0.25
                    CHECK(rig.kilnSensor.GetBoardTemp() == doctest::Approx(rig.bench.GetModel().GetBoardTemp()).epsilon(0.01));
                }
            }
        }

        TEST_CASE("The kiln and the case can have different chips")
        {
            Rig rig;
            rig.Do({"chip", "case", "max31856", "t"});
            rig.Do({"kiln", "hold", "900"});
            rig.Do({"case", "45"});
            SensorConfig config;
            config.chip = SensorChip::Max31856;
            config.type = ThermocoupleType::T;
            rig.caseSensor.Configure(config);
            rig.Configure(SensorChip::Max31855, ThermocoupleType::K);
            rig.Run(2s);
            CHECK(std::fabs(rig.kilnSensor.GetTemp() - 900.0F) < 0.6F);
            CHECK(std::fabs(rig.caseSensor.GetTemp() - 45.0F) < 0.01F);
            const std::string status = rig.Do({"status"});
            CHECK(status.find("900.0 C held, max31855 type k, sensor ok\n") != std::string::npos);
            CHECK(status.find("45.0 C held, max31856 type t, sensor ok\n") != std::string::npos);
        }

        TEST_CASE("A cold type B reads 250, and is right once it's hot")
        {
            Rig rig;
            rig.Do({"chip", "kiln", "max31856", "b"});
            rig.Configure(SensorChip::Max31856, ThermocoupleType::B);
            rig.Run(2s);
            CHECK(rig.kilnSensor.IsValid());
            CHECK(rig.kilnSensor.GetTemp() == 250.0F);
            CHECK((rig.kiln.answer.at(16U) & 0x4CU) == 0x40U); // Out of range, but not past its limits
            rig.Do({"kiln", "hold", "300"});
            rig.Run(200ms);
            CHECK(rig.kilnSensor.GetTemp() == 300.0F);
        }

        TEST_CASE("The wrong thermocouple type gives a wrong temperature")
        {
            // From NIST's tables, with the board at 20 C: 41.276 mV of type K is what a type J gives at 733 C, and a type N at 1131.5 C
            struct Row
            {
                ThermocoupleType chosen;
                double expected;
            };
            for (const Row& row : {Row{ThermocoupleType::J, 733.0}, Row{ThermocoupleType::N, 1131.5}, Row{ThermocoupleType::K, 1000.0}})
            {
                CAPTURE(static_cast<int>(row.chosen));
                Max31856 chip;
                chip.SetInputs({1000.0, 0.0, ThermocoupleType::K, ChipState::Ok, 0U});
                SensorConfig config;
                config.chip = SensorChip::Max31856;
                config.type = row.chosen;
                Max31856Settings request = GetMax31856Settings(config);
                const std::uint8_t start[] = {0x80U, request.at(0U)};
                request.at(0U) = 0x81U;
                chip.Receive(request.data(), request.size());
                chip.Receive(start, 2U);
                const auto answer = chip.GetAnswer();
                const double temp = ((answer[13] << 16) | (answer[14] << 8) | answer[15]) / 32 / 128.0;
                CHECK(std::fabs(temp - row.expected) < 1.5);
            }

            // A type K at 1000 C gives twice what a type T ever does, so the chip can tell
            Rig rig;
            rig.Do({"chip", "kiln", "max31856"});
            rig.Do({"kiln", "hold", "1000"});
            rig.Configure(SensorChip::Max31856, ThermocoupleType::T);
            rig.Run(2s);
            CHECK_FALSE(rig.kilnSensor.IsValid());

            // A type B gives so little that it looks cold as a type T
            rig.Do({"chip", "kiln", "max31856", "b"});
            rig.Run(2s);
            CHECK(rig.kilnSensor.IsValid());
            CHECK(rig.kilnSensor.GetTemp() < 160.0F);
        }

        TEST_CASE("The wrong chip never gives a temperature")
        {
            for (const bool isMax31856 : {false, true})
            {
                CAPTURE(isMax31856);
                Rig rig;
                rig.Do({"chip", "kiln", isMax31856 ? "max31856" : "max31855"});
                rig.Do({"kiln", "hold", "500"});
                rig.Configure(isMax31856 ? SensorChip::Max31855 : SensorChip::Max31856, ThermocoupleType::K);
                rig.Run(5s);
                CHECK(rig.kilnSensor.GetTemp() == 0.0F);
                CHECK(rig.kilnSensor.GetAge() > 3s);
            }
        }

        TEST_CASE("A MAX31856's faults reach the driver, and it recovers")
        {
            struct Row
            {
                const char* name;
                SensorError error;
            };
            Rig rig;
            rig.Do({"chip", "kiln", "max31856"});
            rig.Do({"kiln", "hold", "500"});
            rig.Configure(SensorChip::Max31856, ThermocoupleType::K);
            rig.Run(2s);
            for (const Row& row : {Row{"open", SensorError::OpenCircuit}, Row{"gnd", SensorError::None}, Row{"vcc", SensorError::None},
                                   Row{"dead", SensorError::None}, Row{"missing", SensorError::None}})
            {
                CAPTURE(row.name);
                rig.Do({"kiln", "hold", "500"});
                rig.Run(2s);
                REQUIRE(rig.kilnSensor.GetTemp() == 500.0F);
                rig.Do({"sensor", "kiln", row.name});
                rig.Do({"kiln", "hold", "700"});
                rig.Run(200ms);
                CHECK_FALSE(rig.kilnSensor.IsValid());
                CHECK(rig.kilnSensor.GetError() == row.error);
                CHECK(rig.kilnSensor.GetTemp() == 500.0F);
                rig.Do({"sensor", "kiln", "ok"});
                rig.Run(2s);
                CHECK(rig.kilnSensor.IsValid());
                CHECK(rig.kilnSensor.GetTemp() == 700.0F);
            }
        }

        TEST_CASE("After a dip in its supply, a MAX31856 is set up again")
        {
            Rig rig;
            rig.Do({"chip", "kiln", "max31856"});
            rig.Do({"kiln", "hold", "500"});
            rig.Configure(SensorChip::Max31856, ThermocoupleType::K);
            rig.Run(2s);
            REQUIRE(rig.Do({"sensor", "kiln", "dip"}) == "ok\n");
            rig.Do({"kiln", "hold", "510"});
            rig.Run(500ms);
            CHECK(rig.kilnSensor.GetTemp() == 500.0F);
            CHECK(rig.kilnSensor.GetAge() >= 300ms);
            rig.Run(1s);
            CHECK(rig.kilnSensor.GetTemp() == 510.0F);
        }

        TEST_CASE("A chip whose limits are zero reports an error at any temperature, until the driver sets them")
        {
            Max31856 chip;
            const std::uint8_t start[] = {0x80U, 0x90U};
            chip.Receive(start, 2U);
            CHECK((chip.GetAnswer().at(16U) & 0x0CU) == 0x08U);
            chip.SetInputs({-20.0, 20.0, ThermocoupleType::K, ChipState::Ok, 0U});
            CHECK((chip.GetAnswer().at(16U) & 0x0CU) == 0x04U);

            SensorConfig config;
            config.chip = SensorChip::Max31856;
            Max31856Settings request = GetMax31856Settings(config);
            request.at(0U) = 0x81U;
            chip.Receive(request.data(), request.size());
            CHECK(chip.GetAnswer().at(16U) == 0U);
            for (const double temp : {-250.0, 1400.0})
            {
                chip.SetInputs({temp, 20.0, ThermocoupleType::K, ChipState::Ok, 0U});
                CHECK(chip.GetAnswer().at(16U) == 0x40U); // Held at the limit, so not past it
            }
        }

        TEST_CASE("A MAX31856 only measures when it's told to, and only checks for an open circuit when it's told to")
        {
            Max31856 chip;
            chip.SetInputs({400.0, 20.0, ThermocoupleType::K, ChipState::Open, 0U});
            CHECK(chip.GetAnswer().at(13U) == 0U);
            CHECK(chip.GetAnswer().at(16U) == 0U);
            const std::uint8_t unchecked[] = {0x80U, 0x80U};
            chip.Receive(unchecked, 2U);
            CHECK((chip.GetAnswer().at(16U) & 0x01U) == 0U);
            const std::uint8_t checked[] = {0x80U, 0x90U};
            chip.Receive(checked, 2U);
            CHECK((chip.GetAnswer().at(16U) & 0x01U) == 1U);
            const std::uint8_t readingBack[] = {0x00U, 0x55U}; // Not a write
            chip.Receive(readingBack, 2U);
            chip.Receive(readingBack, 0U);
            CHECK(chip.GetAnswer().at(1U) == 0x90U);
            chip.SetInputs({400.0, 200.0, ThermocoupleType::K, ChipState::Ok, 0U});
            CHECK((chip.GetAnswer().at(16U) & 0x30U) == 0x20U); // The board is too hot
        }

        TEST_CASE("Mistakes in the chip command are explained")
        {
            Bench bench;
            const std::string usage = "error: use chip kiln|case max31855|max31856 [k|j|n|r|s|t|e|b]\n";
            CHECK(bench.Execute({"chip"}) == usage);
            CHECK(bench.Execute({"chip", "kiln"}) == usage);
            CHECK(bench.Execute({"chip", "room", "max31856"}) == usage);
            CHECK(bench.Execute({"chip", "kiln", "max6675"}) == usage);
            CHECK(bench.Execute({"chip", "kiln", "max31856", "x"}) == usage);
            CHECK(bench.Execute({"chip", "kiln", "max31856", "k", "k"}) == usage);
            CHECK(bench.Execute({"chip", "kiln", "max31855", "b"}) == "error: there's no MAX31855 for type B\n");

            // What's fitted isn't a fault, so it stays
            CHECK(bench.Execute({"chip", "kiln", "max31856", "s"}) == "ok\n");
            CHECK(bench.Execute({"sensor", "kiln", "open"}) == "ok\n");
            CHECK(bench.Execute({"normal"}) == "ok\n");
            CHECK(bench.Execute({"status"}).find("max31856 type s, sensor ok\n") != std::string::npos);
        }
    }
}
