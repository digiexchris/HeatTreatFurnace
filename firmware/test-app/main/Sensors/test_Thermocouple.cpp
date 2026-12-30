#include <doctest/doctest.h>

#include "FurnaceBench/Max31855.hpp"
#include "Sensors/Thermocouple.hpp"
#include "Sensors/ThermocoupleCurve.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

namespace HeatTreatFurnace::Test
{
    using namespace Sensors;
    using namespace std::chrono_literals;
    using Control::Millis;
    using Control::SensorError;

    namespace
    {
        constexpr Millis CYCLE{100};
        constexpr ThermocoupleType ALL_TYPES[] = {ThermocoupleType::K, ThermocoupleType::J, ThermocoupleType::N, ThermocoupleType::R,
                                                  ThermocoupleType::S, ThermocoupleType::T, ThermocoupleType::E};

        Max31855Data ToBytes(std::uint32_t aFrame)
        {
            const auto byte = [aFrame](unsigned aShift) { return static_cast<std::uint8_t>(aFrame >> aShift); };
            return Max31855Data{{byte(24U), byte(16U), byte(8U), byte(0U)}};
        }

        /// Sends the same 32 bits each time
        class FakeMax31855 : public ISpiDevice
        {
        public:
            std::uint32_t frame = 0U;
            bool isBusWorking = true;
            int mode = -1;
            int reads = 0;

            bool SetMode(std::uint8_t aMode) override
            {
                mode = aMode;
                return isBusWorking;
            }

            bool Transfer(etl::span<const std::uint8_t> someOutput, etl::span<std::uint8_t> anInput) override
            {
                REQUIRE(someOutput.size() == anInput.size());
                REQUIRE(anInput.size() == 4U);
                const Max31855Data data = ToBytes(frame);
                std::copy(data.begin(), data.end(), anInput.begin());
                ++reads;
                return isBusWorking;
            }
        };

        /// The registers of a MAX31856, as its datasheet describes them
        class FakeMax31856 : public ISpiDevice
        {
        public:
            std::vector<std::uint8_t> registers;
            double temp = 20.0;
            double boardTemp = 25.0;
            std::uint8_t status = 0U;
            bool isMissing = false;
            bool isBusWorking = true;
            int mode = -1;
            int starts = 0;
            int changesWhileMeasuring = 0;

            FakeMax31856()
            {
                CutPower();
            }

            /// Back to the values it starts with
            void CutPower()
            {
                registers = {0x00, 0x03, 0xFF, 0x7F, 0xC0, 0x7F, 0xFF, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
            }

            bool SetMode(std::uint8_t aMode) override
            {
                mode = aMode;
                return isBusWorking;
            }

            bool Transfer(etl::span<const std::uint8_t> someOutput, etl::span<std::uint8_t> anInput) override
            {
                REQUIRE(someOutput.size() == anInput.size());
                std::fill(anInput.begin(), anInput.end(), 0xFF);
                if (!isMissing)
                {
                    Measure();
                    const bool isWriting = (someOutput[0] & 0x80U) != 0U;
                    std::size_t address = someOutput[0] & 0x7FU;
                    for (std::size_t i = 1U; i < someOutput.size(); ++i, ++address)
                    {
                        REQUIRE(address < registers.size());
                        if (isWriting)
                        {
                            changesWhileMeasuring += ((address == 1U) && IsMeasuring()) ? 1 : 0;
                            starts += ((address == 0U) && ((someOutput[i] & 0x80U) != 0U)) ? 1 : 0;
                            registers[address] = someOutput[i];
                        }
                        else
                        {
                            anInput[i] = registers[address];
                        }
                    }
                }
                return isBusWorking;
            }

        private:
            [[nodiscard]] bool IsMeasuring() const
            {
                return (registers[0] & 0x80U) != 0U;
            }

            void Measure()
            {
                if (IsMeasuring())
                {
                    const auto board = static_cast<std::uint32_t>(std::lround(boardTemp * 64.0)) << 2U;
                    const auto probe = static_cast<std::uint32_t>(std::lround(temp * 128.0)) << 5U;
                    registers[10] = static_cast<std::uint8_t>(board >> 8U);
                    registers[11] = static_cast<std::uint8_t>(board);
                    registers[12] = static_cast<std::uint8_t>(probe >> 16U);
                    registers[13] = static_cast<std::uint8_t>(probe >> 8U);
                    registers[14] = static_cast<std::uint8_t>(probe);
                    registers[15] = status;
                }
            }
        };

        void Run(Thermocouple& aSensor, Millis aTime)
        {
            for (Millis time{0}; time < aTime; time += CYCLE)
            {
                aSensor.Update(CYCLE);
            }
        }

        SensorConfig ForMax31856()
        {
            SensorConfig config;
            config.chip = SensorChip::Max31856;
            return config;
        }
    }

    TEST_SUITE("Thermocouples")
    {
        TEST_CASE("Each type's curve matches NIST's published table")
        {
            struct Row
            {
                ThermocoupleType type;
                double temp;
                double millivolts;
            };
            const Row rows[] = {
                {ThermocoupleType::K, -100.0, -3.554}, {ThermocoupleType::K, 100.0, 4.096}, {ThermocoupleType::K, 500.0, 20.644},
                {ThermocoupleType::K, 1000.0, 41.276}, {ThermocoupleType::K, 1200.0, 48.838}, {ThermocoupleType::K, 1300.0, 52.410},
                {ThermocoupleType::J, 100.0, 5.269}, {ThermocoupleType::J, 500.0, 27.393}, {ThermocoupleType::J, 1000.0, 57.953},
                {ThermocoupleType::N, 100.0, 2.774}, {ThermocoupleType::N, 1000.0, 36.256}, {ThermocoupleType::N, 1300.0, 47.513},
                {ThermocoupleType::R, 100.0, 0.647}, {ThermocoupleType::R, 1000.0, 10.506}, {ThermocoupleType::R, 1500.0, 17.451},
                {ThermocoupleType::S, 100.0, 0.646}, {ThermocoupleType::S, 1000.0, 9.587}, {ThermocoupleType::S, 1500.0, 15.582},
                {ThermocoupleType::T, -100.0, -3.379}, {ThermocoupleType::T, 100.0, 4.279}, {ThermocoupleType::T, 400.0, 20.872},
                {ThermocoupleType::E, 100.0, 6.319}, {ThermocoupleType::E, 500.0, 37.005}, {ThermocoupleType::E, 1000.0, 76.373}};
            for (const Row& row : rows)
            {
                CAPTURE(static_cast<int>(row.type));
                CAPTURE(row.temp);
                CHECK(std::abs(ToMillivolts(row.type, row.temp) - row.millivolts) < 0.0006);
            }
        }

        TEST_CASE("The curves always rise, have no steps, and convert back to the same temperature")
        {
            for (const ThermocoupleType type : ALL_TYPES)
            {
                CAPTURE(static_cast<int>(type));
                double before = ToMillivolts(type, -40.0);
                for (double temp = -39.0; temp <= GetMaxTemp(type); temp += 1.0)
                {
                    CAPTURE(temp);
                    const double millivolts = ToMillivolts(type, temp);
                    CHECK(millivolts > before);
                    CHECK(millivolts - before < 0.09);
                    CHECK(std::abs(ToTemperature(type, millivolts) - temp) < 0.01);
                    before = millivolts;
                }
            }
        }

        TEST_CASE("A MAX31855's straight line is corrected for every type, whatever the board's temperature")
        {
            for (const ThermocoupleType type : ALL_TYPES)
            {
                for (const double board : {-10.0, 25.0, 60.0})
                {
                    for (double temp = 0.0; temp <= GetMaxTemp(type); temp += 50.0)
                    {
                        CAPTURE(static_cast<int>(type));
                        CAPTURE(board);
                        CAPTURE(temp);
                        const double reported = board + ((ToMillivolts(type, temp) - ToMillivolts(type, board)) * 1000.0 / GetMax31855Gain(type));
                        const Sample sample = DecodeMax31855(ToBytes(FurnaceBench::EncodeMax31855(reported, board, FurnaceBench::ChipState::Ok)), type);
                        CHECK(sample.isValid);
                        CHECK(std::abs(sample.temp - temp) < 0.6); // It reports steps of 0.25
                        CHECK(sample.boardTemp == doctest::Approx(board));
                    }
                }
            }
        }

        TEST_CASE("A type K at 1200 reads 16 low without the correction")
        {
            CHECK(FurnaceBench::ToMax31855Temp(ThermocoupleType::K, 1200.0, 25.0) == doctest::Approx(1184.0).epsilon(0.0002));
        }

        TEST_CASE("A MAX31855's faults give a reason, and never a temperature")
        {
            using FurnaceBench::ChipState;
            struct Row
            {
                ChipState state;
                SensorError error;
            };
            for (const Row& row : {Row{ChipState::Open, SensorError::OpenCircuit}, Row{ChipState::ShortToGround, SensorError::ShortToGround},
                                   Row{ChipState::ShortToSupply, SensorError::ShortToSupply}, Row{ChipState::Dead, SensorError::None},
                                   Row{ChipState::Missing, SensorError::None}})
            {
                CAPTURE(static_cast<int>(row.state));
                FakeMax31855 chip;
                Thermocouple sensor(chip);
                sensor.Configure(SensorConfig{});
                chip.frame = FurnaceBench::EncodeMax31855(100.0, 25.0, ChipState::Ok);
                Run(sensor, 300ms);
                CHECK(sensor.IsValid());
                const float good = sensor.GetTemp();
                CHECK(good == doctest::Approx(100.0F).epsilon(0.01));

                chip.frame = FurnaceBench::EncodeMax31855(900.0, 25.0, row.state);
                Run(sensor, 500ms);
                CHECK_FALSE(sensor.IsValid());
                CHECK(sensor.GetError() == row.error);
                CHECK(sensor.GetTemp() == good);
                CHECK(sensor.GetBoardTemp() == 25.0F);
                CHECK(sensor.GetAge() == 500ms);

                chip.frame = FurnaceBench::EncodeMax31855(100.0, 25.0, ChipState::Ok);
                sensor.Update(CYCLE);
                CHECK(sensor.IsValid());
                CHECK(sensor.GetError() == SensorError::None);
                CHECK(sensor.GetAge() == 0ms);
            }
        }

        TEST_CASE("A fault with no reason, and any bit that should be zero, are bad readings")
        {
            const std::uint32_t good = FurnaceBench::EncodeMax31855(100.0, 25.0, FurnaceBench::ChipState::Ok);
            CHECK(DecodeMax31855(ToBytes(good), ThermocoupleType::K).isValid);
            for (const std::uint32_t bit : {0x1U, 0x2U, 0x4U, 0x8U, 0x10000U, 0x20000U})
            {
                CAPTURE(bit);
                CHECK_FALSE(DecodeMax31855(ToBytes(good | bit), ThermocoupleType::K).isValid);
            }
        }

        TEST_CASE("A MAX31856 is set up while stopped, then read")
        {
            FakeMax31856 chip;
            chip.temp = 1234.5;
            chip.boardTemp = 31.25;
            Thermocouple sensor(chip);
            SensorConfig config = ForMax31856();
            config.type = ThermocoupleType::N;
            config.averaging = Averaging::Four;
            config.isMains50Hz = true;
            sensor.Configure(config);
            CHECK(chip.mode == 1);
            CHECK_FALSE(sensor.HasAnswered());

            Run(sensor, 1000ms);
            CHECK(sensor.HasAnswered());
            CHECK(sensor.IsValid());
            CHECK(sensor.GetTemp() == doctest::Approx(1234.5F));
            CHECK(sensor.GetBoardTemp() == doctest::Approx(31.25F));
            CHECK(chip.registers[0] == 0x91U); // Always measuring, open circuit check, 50 Hz
            CHECK(chip.registers[1] == 0x24U); // Average 4, type N
            CHECK((chip.registers[2] & 0x3U) == 0U); // Reports open circuits and wrong voltages
            CHECK(chip.registers[3] == 0x7FU); // The board's limits: 127 and -64
            CHECK(chip.registers[4] == 0xC0U);

            config.isMains50Hz = false;
            config.averaging = Averaging::Two;
            sensor.Configure(config);
            Run(sensor, 1000ms);
            CHECK(chip.registers[0] == 0x90U);
            CHECK(chip.registers[1] == 0x14U);
            CHECK(chip.changesWhileMeasuring == 0);
        }

        TEST_CASE("Each type has its own code in a MAX31856")
        {
            struct Row
            {
                ThermocoupleType type;
                int code;
            };
            for (const Row& row : {Row{ThermocoupleType::B, 0}, Row{ThermocoupleType::E, 1}, Row{ThermocoupleType::J, 2}, Row{ThermocoupleType::K, 3},
                                   Row{ThermocoupleType::N, 4}, Row{ThermocoupleType::R, 5}, Row{ThermocoupleType::S, 6}, Row{ThermocoupleType::T, 7}})
            {
                SensorConfig config = ForMax31856();
                config.type = row.type;
                CHECK(GetMax31856Settings(config).at(1U) == row.code);
            }
        }

        TEST_CASE("A MAX31856's temperature limits are always set to its thermocouple's range")
        {
            struct Row
            {
                ThermocoupleType type;
                double lowest;
                double highest;
            };
            for (const Row& row : {Row{ThermocoupleType::B, 250.0, 1820.0}, Row{ThermocoupleType::E, -200.0, 1000.0},
                                   Row{ThermocoupleType::J, -210.0, 1200.0}, Row{ThermocoupleType::K, -200.0, 1372.0},
                                   Row{ThermocoupleType::N, -200.0, 1300.0}, Row{ThermocoupleType::R, -50.0, 1768.0},
                                   Row{ThermocoupleType::S, -50.0, 1768.0}, Row{ThermocoupleType::T, -200.0, 400.0}})
            {
                CAPTURE(static_cast<int>(row.type));
                FakeMax31856 chip;
                std::fill(chip.registers.begin() + 3, chip.registers.begin() + 9, std::uint8_t{0}); // As some chips start
                Thermocouple sensor(chip);
                SensorConfig config = ForMax31856();
                config.type = row.type;
                sensor.Configure(config);
                Run(sensor, 1000ms);
                const auto getLimit = [&chip](std::size_t anIndex)
                { return static_cast<std::int16_t>((chip.registers[anIndex] << 8) | chip.registers[anIndex + 1U]) / 16.0; };
                CHECK(getLimit(5U) == row.highest);
                CHECK(getLimit(7U) == row.lowest);
                CHECK(chip.registers[3] == 0x7FU);
                CHECK(chip.registers[4] == 0xC0U);
            }
        }

        TEST_CASE("A MAX31856 reads below zero")
        {
            FakeMax31856 chip;
            chip.temp = -10.5;
            chip.boardTemp = -5.5;
            Thermocouple sensor(chip);
            sensor.Configure(ForMax31856());
            Run(sensor, 1000ms);
            CHECK(sensor.GetTemp() == doctest::Approx(-10.5F));
            CHECK(sensor.GetBoardTemp() == doctest::Approx(-5.5F));
        }

        TEST_CASE("A MAX31856's faults are bad readings, but its limits alone aren't")
        {
            FakeMax31856 chip;
            chip.temp = 500.0;
            Thermocouple sensor(chip);
            sensor.Configure(ForMax31856());
            Run(sensor, 1000ms);
            chip.temp = 900.0;
            for (const std::uint8_t status : {0x01, 0x02, 0x40, 0x80})
            {
                CAPTURE(status);
                chip.status = status;
                sensor.Update(CYCLE);
                CHECK_FALSE(sensor.IsValid());
                CHECK(sensor.GetTemp() == 500.0F);
                CHECK(sensor.GetError() == (status == 0x01 ? SensorError::OpenCircuit : SensorError::None));
            }
            chip.status = 0x3C;
            sensor.Update(CYCLE);
            CHECK(sensor.IsValid());
            CHECK(sensor.GetTemp() == 900.0F);
        }

        TEST_CASE("A cold type B shows the lowest it can, without a fault, but a broken one is still a fault")
        {
            FakeMax31856 chip;
            chip.temp = 250.0;
            chip.status = 0x40; // Out of range
            Thermocouple sensor(chip);
            SensorConfig config = ForMax31856();
            config.type = ThermocoupleType::B;
            sensor.Configure(config);
            Run(sensor, 1000ms);
            CHECK(sensor.IsValid());
            CHECK(sensor.GetTemp() == 250.0F);
            for (const std::uint8_t status : {0x01, 0x02, 0x80})
            {
                chip.status = status;
                sensor.Update(CYCLE);
                CHECK_FALSE(sensor.IsValid());
            }
        }

        TEST_CASE("A MAX31856 that loses its settings is set up again, and its zeros are never taken as a temperature")
        {
            FakeMax31856 chip;
            chip.temp = 800.0;
            Thermocouple sensor(chip);
            sensor.Configure(ForMax31856());
            Run(sensor, 1000ms);
            REQUIRE(sensor.GetTemp() == 800.0F);

            chip.CutPower();
            chip.temp = 790.0;
            int badReadings = 0;
            Millis oldest{0};
            for (int i = 0; i < 11; ++i)
            {
                sensor.Update(CYCLE);
                badReadings += sensor.IsValid() ? 0 : 1;
                oldest = std::max(oldest, sensor.GetAge());
                CHECK(sensor.GetTemp() >= 790.0F);
            }
            CHECK(sensor.GetTemp() == 790.0F);
            CHECK(badReadings == 1); // Not enough for a fault by itself
            CHECK(oldest >= 700ms); // It's known to be old
            CHECK(oldest <= 1000ms);
            CHECK(chip.starts == 2);
        }

        TEST_CASE("A missing MAX31856, or a MAX31855 in its place, goes stale")
        {
            for (const bool isOtherChip : {false, true})
            {
                CAPTURE(isOtherChip);
                FakeMax31856 missing;
                missing.isMissing = true;
                class Other : public ISpiDevice
                {
                public:
                    bool SetMode(std::uint8_t) override { return true; }
                    bool Transfer(etl::span<const std::uint8_t>, etl::span<std::uint8_t> anInput) override
                    {
                        const Max31855Data data = ToBytes(FurnaceBench::EncodeMax31855(100.0, 25.0, FurnaceBench::ChipState::Ok));
                        for (std::size_t i = 0U; i < anInput.size(); ++i)
                        {
                            anInput[i] = i < data.size() ? data.at(i) : std::uint8_t{0U};
                        }
                        return true;
                    }
                } other;
                Thermocouple sensor(isOtherChip ? static_cast<ISpiDevice&>(other) : missing);
                sensor.Configure(ForMax31856());
                Run(sensor, 5s);
                CHECK(sensor.HasAnswered());
                CHECK(sensor.GetAge() > 3s);
                CHECK(sensor.GetTemp() == 0.0F);
            }
        }

        TEST_CASE("A MAX31856 where a MAX31855 should be is a bad reading")
        {
            FakeMax31856 chip;
            chip.temp = 100.0;
            Thermocouple sensor(chip);
            sensor.Configure(SensorConfig{});
            CHECK(chip.mode == 0);
            Run(sensor, 1s);
            CHECK_FALSE(sensor.IsValid());
            CHECK(sensor.GetTemp() == 0.0F);
        }

        TEST_CASE("A failed transfer is a bad reading, with either chip")
        {
            FakeMax31855 first;
            FakeMax31856 second;
            first.frame = FurnaceBench::EncodeMax31855(100.0, 25.0, FurnaceBench::ChipState::Ok);
            Thermocouple sensors[] = {Thermocouple(first), Thermocouple(second)};
            sensors[0].Configure(SensorConfig{});
            sensors[1].Configure(ForMax31856());
            for (Thermocouple& sensor : sensors)
            {
                Run(sensor, 1000ms);
                CHECK(sensor.IsValid());
            }
            first.isBusWorking = false;
            second.isBusWorking = false;
            for (Thermocouple& sensor : sensors)
            {
                sensor.Update(CYCLE);
                CHECK_FALSE(sensor.IsValid());
                CHECK(sensor.GetAge() == CYCLE);
                sensor.Configure(ForMax31856());
                CHECK_FALSE(sensor.IsValid());
            }
        }

        TEST_CASE("New settings keep the last temperature, which isn't old while the chip restarts")
        {
            FakeMax31856 chip;
            chip.temp = 300.0;
            Thermocouple sensor(chip);
            sensor.Configure(ForMax31856());
            Run(sensor, 1000ms);
            SensorConfig config = ForMax31856();
            config.offset = -4.5F;
            sensor.Configure(config);
            for (int i = 0; i < 8; ++i)
            {
                sensor.Update(CYCLE);
                CHECK(sensor.IsValid());
                CHECK(sensor.GetAge() == 0ms);
                CHECK(sensor.GetTemp() == 300.0F);
            }
            Run(sensor, 200ms);
            CHECK(sensor.GetTemp() == 295.5F);
        }

        TEST_CASE("A MAX31855 is given time to power up, then read every cycle")
        {
            FakeMax31855 chip;
            chip.frame = FurnaceBench::EncodeMax31855(20.0, 20.0, FurnaceBench::ChipState::Ok);
            Thermocouple sensor(chip);
            sensor.Configure(SensorConfig{});
            CHECK(chip.mode == 0);
            sensor.Update(CYCLE);
            CHECK(chip.reads == 0);
            CHECK_FALSE(sensor.HasAnswered());
            sensor.Update(CYCLE);
            CHECK(chip.reads == 1);
            CHECK(sensor.HasAnswered());
            Run(sensor, 1s);
            CHECK(chip.reads == 11);
        }
    }
}
