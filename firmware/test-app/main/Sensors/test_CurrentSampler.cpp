#include <doctest/doctest.h>
#include "Sensors/CurrentSampler.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace HeatTreatFurnace::Test
{
    using namespace Sensors;
    using Control::Micros;

    namespace
    {
        /// A current transformer's signal, sampled and delivered in blocks as the ESP32's driver does
        struct Signal
        {
            CurrentSampler sampler;
            Micros now{1'000'000};
            double hz = 60.0;
            double middle = 2048.0;
            double rms = 0.0;
            double noise = 0.0;
            int blockSize = 100;
            std::uint32_t random = 1U;
            std::vector<std::uint16_t> block;

            double GetNoise()
            {
                random = random * 1664525U + 1013904223U;
                return noise * (static_cast<double>(random >> 16U) / 32768.0 - 1.0);
            }

            /// @param aRequest Ask for a measurement ending at this time from now, or negative for none
            CurrentReport Run(int aMillis, int aRequest = -1, bool anIsOn = false)
            {
                Add(aMillis, aRequest, anIsOn);
                return sampler.Take();
            }

            void Add(int aMillis, int aRequest = -1, bool anIsOn = false)
            {
                const Micros end = now + Micros{aMillis * 1000};
                const Micros request = now + Micros{aRequest * 1000};
                while (now < end)
                {
                    now += Micros{CurrentSampler::SAMPLE_TIME};
                    const double angle = 2.0 * 3.141592653589793 * hz * static_cast<double>(now.count()) / 1.0e6;
                    const double value = middle + GetNoise() + rms * std::sqrt(2.0) * std::sin(angle);
                    block.push_back(static_cast<std::uint16_t>(std::lround(std::clamp(value, 0.0, 4095.0))));
                    if (aRequest >= 0 && now == request)
                    {
                        sampler.Request(now, anIsOn);
                    }
                    if (static_cast<int>(block.size()) == blockSize)
                    {
                        sampler.AddSamples(block, now);
                        block.clear();
                    }
                }
            }
        };
    }

    TEST_CASE("CurrentSampler: gives the RMS at either line frequency, wherever the middle is")
    {
        for (const double hz : {50.0, 60.0})
        {
            for (const double middle : {1500.0, 2048.0, 2500.0})
            {
                for (const double rms : {5.0, 100.0, 900.0})
                {
                    Signal signal;
                    signal.hz = hz;
                    signal.middle = middle;
                    signal.rms = rms;
                    signal.Run(300);
                    const CurrentReport report = signal.Run(100);
                    CAPTURE(hz);
                    CAPTURE(middle);
                    CAPTURE(rms);
                    // Below about 42 the cycles are too faint to time, so 50 Hz is measured over 60 Hz's window
                    const double margin = rms < 50.0 ? 0.1 : 0.005;
                    CHECK(GetRms(report.latest) == doctest::Approx(rms).epsilon(margin));
                    CHECK(GetRms(report.peak) == doctest::Approx(rms).epsilon(margin * 1.5));
                    CHECK(static_cast<double>(report.middle) == doctest::Approx(middle).epsilon(0.01));
                    CHECK(report.lastSample == signal.now);
                }
            }
        }
    }

    TEST_CASE("CurrentSampler: reads zero for a steady signal, and nothing before 2 cycles have passed")
    {
        Signal steady;
        const CurrentReport report = steady.Run(100);
        CHECK(GetRms(report.latest) == 0.0F);
        CHECK(GetRms(report.peak) == 0.0F);
        CHECK(report.mainsCycle == Micros{0});

        Signal signal;
        signal.rms = 500.0;
        CHECK(GetRms(signal.Run(30).peak) == 0.0F);
        CHECK(GetRms(signal.Run(5).peak) == doctest::Approx(500.0).epsilon(0.02));
    }

    TEST_CASE("CurrentSampler: finds the line frequency within 3 cycles, and keeps it when the current stops")
    {
        for (const double hz : {45.0, 50.0, 60.0, 65.0})
        {
            Signal signal;
            signal.hz = hz;
            signal.noise = 20.0;
            CHECK(signal.Run(1000).mainsCycle == Micros{0});
            signal.rms = 400.0;
            const Micros first = signal.Run(static_cast<int>(3500.0 / hz) + 5).mainsCycle;
            CAPTURE(hz);
            CHECK(static_cast<double>(first.count()) == doctest::Approx(1.0e6 / hz).epsilon(0.01));
            const Micros later = signal.Run(1000).mainsCycle;
            CHECK(static_cast<double>(later.count()) == doctest::Approx(1.0e6 / hz).epsilon(0.004));
            signal.rms = 0.0;
            CHECK(static_cast<double>(signal.Run(2000).mainsCycle.count()) == doctest::Approx(1.0e6 / hz).epsilon(0.004));
        }
    }

    TEST_CASE("CurrentSampler: ignores cycles that can't be the mains")
    {
        for (const double hz : {20.0, 35.0, 80.0, 400.0})
        {
            Signal signal;
            signal.hz = hz;
            signal.rms = 400.0;
            CAPTURE(hz);
            CHECK(signal.Run(1000).mainsCycle == Micros{0});
        }
    }

    TEST_CASE("CurrentSampler: a measurement covers only the 2 cycles before the time asked for")
    {
        for (const int size : {1, 37, 100})
        {
            Signal signal;
            signal.blockSize = size;
            signal.Run(100);
            signal.rms = 500.0;
            // Ends with the current, so any sample from after it would lower the result
            signal.Run(50, 50, true);
            signal.rms = 0.0;
            CurrentReport report = signal.Run(100);
            CAPTURE(size);
            CHECK(report.onChecks == 1U);
            CHECK(report.offChecks == 0U);
            CHECK(GetRms(report.on) == doctest::Approx(500.0).epsilon(0.01));
            CHECK(GetRms(report.latest) == 0.0F);

            report = signal.Run(100, 50, false);
            CHECK(report.onChecks == 1U);
            CHECK(report.offChecks == 1U);
            CHECK(GetRms(report.off) == 0.0F);
            CHECK(GetRms(report.on) == doctest::Approx(500.0).epsilon(0.01));
        }
    }

    TEST_CASE("CurrentSampler: a measurement asked for late uses the next sample")
    {
        Signal signal;
        signal.rms = 300.0;
        signal.Run(200);
        signal.sampler.Request(signal.now - Micros{2000}, true);
        CHECK(signal.Run(0).onChecks == 0U);
        const CurrentReport report = signal.Run(5);
        CHECK(report.onChecks == 1U);
        CHECK(GetRms(report.on) == doctest::Approx(300.0).epsilon(0.01));
    }

    TEST_CASE("CurrentSampler: the peak catches a pulse between two reads, once")
    {
        Signal signal;
        signal.Run(200);
        signal.rms = 800.0;
        signal.Add(50);
        signal.rms = 0.0;
        const CurrentReport report = signal.Run(100);
        CHECK(GetRms(report.latest) == 0.0F);
        CHECK(GetRms(report.peak) == doctest::Approx(800.0).epsilon(0.02));
        CHECK(GetRms(signal.Run(5).peak) == 0.0F);
    }

    TEST_CASE("CurrentSampler: compares peaks fairly when the number of samples changes")
    {
        // 50 Hz's window has more samples than the 60 Hz it starts with
        Signal signal;
        signal.hz = 50.0;
        signal.rms = 500.0;
        const CurrentReport report = signal.Run(1000);
        CHECK(GetRms(report.peak) == doctest::Approx(500.0).epsilon(0.1));
        signal.rms = 100.0;
        signal.Run(100);
        CHECK(GetRms(signal.Run(100).peak) == doctest::Approx(100.0).epsilon(0.02));
    }

    TEST_CASE("CurrentSampler: skips a measurement when samples were lost, and recovers")
    {
        Signal signal;
        signal.rms = 300.0;
        signal.Run(200);
        const Micros cycle = signal.Run(0).mainsCycle;
        signal.now += Micros{3000};
        CurrentReport report = signal.Run(20, 10, true);
        CHECK(report.onChecks == 0U);
        report = signal.Run(100, 90, true);
        CHECK(report.onChecks == 1U);
        CHECK(GetRms(report.on) == doctest::Approx(300.0).epsilon(0.01));
        CHECK(report.mainsCycle.count() == doctest::Approx(static_cast<double>(cycle.count())).epsilon(0.004));
    }

    TEST_CASE("CurrentSampler: a late interrupt isn't a gap")
    {
        Signal signal;
        signal.rms = 300.0;
        signal.Run(200);
        signal.now += Micros{1500};
        CHECK(signal.Run(10, 5, true).onChecks == 1U);
    }

    TEST_CASE("CurrentSampler: the middle ignores the current, and moves over about a second if the sensor fails")
    {
        Signal signal;
        signal.Run(100);
        signal.rms = 900.0;
        for (int i = 0; i < 20; ++i)
        {
            CHECK(signal.Run(7).middle == doctest::Approx(2048).epsilon(0.02));
        }
        signal.rms = 0.0;
        signal.middle = 0.0;
        CHECK(signal.Run(100).middle > 1700U);
        CHECK(signal.Run(4000).middle < 40U);
    }

    TEST_CASE("CurrentSampler: copes with the largest signal and bad samples")
    {
        Signal signal;
        signal.rms = 100'000.0; // A square wave between both ends of the range
        const CurrentReport report = signal.Run(1000);
        CHECK(GetRms(report.latest) == doctest::Approx(2047.5).epsilon(0.01));
        CHECK(GetRms(report.peak) == doctest::Approx(2047.5).epsilon(0.02));

        CurrentSampler sampler;
        const std::vector<std::uint16_t> bad(1000U, 65535U);
        sampler.AddSamples(bad, Micros{50'000});
        CHECK(sampler.Take().middle == CurrentSampler::MAX_SAMPLE);
    }
}
