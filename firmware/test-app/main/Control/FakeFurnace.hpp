#ifndef HEATTREATFURNACE_TEST_FAKE_FURNACE_HPP
#define HEATTREATFURNACE_TEST_FAKE_FURNACE_HPP

#include "Control/ControlLoop.hpp"
#include "Control/SsrTimer.hpp"

#include <algorithm>
#include <vector>

namespace HeatTreatFurnace::Test
{
    using namespace Control;

    /// Simple kiln with contactors, an SSR, and faults that can be switched on
    class FakeFurnace : public IFurnaceIo
    {
    public:
        Readings readings;
        std::vector<ControlConfig> configs; ///< Every one it was given
        SsrCommand ssrCommand; ///< The last one
        bool ssr = false;
        bool k1 = false;
        bool k2Hold = false;
        bool ssrStuckOn = false;
        bool k1Welded = false;
        bool k1StuckOpen = false;
        bool elementFailed = false;
        bool k2Welded = false;
        bool isLidSwitchFitted = true;
        bool isThermocoupleOut = false; ///< Reads normally, but not the kiln
        float elementCurrent = 20.0F;
        float sensorOffset = 0.0F;
        float sensorGain = 1.0F;
        bool k1MovedUnderLoad = false;
        Micros poweredTime{0}; ///< During the last Advance
        int k1Closures = 0;
        int watchdogPulses = 0;
        Millis k1Delay{100}; ///< Time K1 takes to move
        float heatRate = 0.5F; ///< °C per second at full power

        FakeFurnace()
        {
            readings.kilnTemp = 20.0F;
            readings.caseTemp = 20.0F;
            readings.isKilnValid = true;
            readings.isCaseValid = true;
            readings.isLidClosed = true;
        }

        void Configure(const ControlConfig& aConfig) override
        {
            configs.push_back(aConfig);
        }

        Readings Read() override
        {
            Readings sensed = readings;
            const auto sense = [this](float aCurrent) { return (aCurrent * sensorGain) + sensorOffset; };
            sensed.current = sense(readings.current);
            sensed.peakCurrent = sense(std::max(peakCurrent, readings.current));
            sensed.ssr = ssrTimer.GetStatus();
            sensed.ssr.onChecks = measured.onChecks;
            sensed.ssr.offChecks = measured.offChecks;
            sensed.ssr.onCurrent = sense(measured.onCurrent);
            sensed.ssr.offCurrent = sense(measured.offCurrent);
            peakCurrent = 0.0F;
            return sensed;
        }

        void SetSsr(const SsrCommand& aCommand) override
        {
            ssrCommand = aCommand;
            ssrTimer.Set(aCommand, now);
            RunTimer();
        }

        void SetK1(bool anIsClosed) override
        {
            if (anIsClosed != k1)
            {
                k1MovedUnderLoad = k1MovedUnderLoad || (readings.current > 0.0F && k2Hold);
                k1Closures += anIsClosed ? 1 : 0;
                k1 = anIsClosed;
                k1Time = Millis{0};
            }
        }

        void SetK2Hold(bool anIsHeld) override
        {
            k2Hold = anIsHeld;
            readings.isK2Closed = (readings.isK2Closed && anIsHeld) || k2Welded;
        }

        void PulseWatchdog() override
        {
            ++watchdogPulses;
        }

        void PressOn()
        {
            readings.isK2Closed = k2Hold;
        }

        [[nodiscard]] bool IsPowered() const
        {
            return readings.isK2Closed && readings.isK1Closed && (ssr || ssrStuckOn) && !elementFailed;
        }

        void Advance(Millis anElapsed)
        {
            k1Time += anElapsed;
            if (k1Time >= k1Delay)
            {
                readings.isK1Closed = ((k1 && (readings.isLidClosed || !isLidSwitchFitted)) || k1Welded) && !k1StuckOpen;
            }
            const Micros end = now + anElapsed;
            Micros powered{0};
            while (now < end)
            {
                const Micros next = std::max(std::min(nextTimer, end), now + Micros{1});
                powered += IsPowered() ? next - now : Micros{0};
                peakCurrent = IsPowered() ? std::max(peakCurrent, elementCurrent) : peakCurrent;
                now = next;
                RunTimer();
            }
            poweredTime = powered;
            readings.current = IsPowered() ? elementCurrent : 0.0F;
            const float seconds = static_cast<float>(anElapsed.count()) / 1000.0F;
            const float heatedSeconds = std::chrono::duration<float>(powered).count();
            readings.kilnTemp += (isThermocoupleOut ? 0.0F : heatRate * heatedSeconds) - ((readings.kilnTemp - 20.0F) * 0.00005F * seconds);
        }

        SsrTimer ssrTimer;

    private:
        void RunTimer()
        {
            const SsrTimer::Step step = ssrTimer.Update(now);
            nextTimer = step.next;
            if (step.isMeasurementDue)
            {
                (step.isMeasurementOn ? measured.onCurrent : measured.offCurrent) = IsPowered() ? elementCurrent : 0.0F;
                ++(step.isMeasurementOn ? measured.onChecks : measured.offChecks);
            }
            ssr = step.isOn;
        }

        SsrStatus measured;
        Micros now{0};
        Micros nextTimer{0};
        float peakCurrent = 0.0F;
        Millis k1Time{0};
    };

    struct ControlFixture
    {
        static constexpr Millis CYCLE{100};

        ControlConfig config;
        FakeFurnace furnace;
        Mailbox mailbox;
        ControlLoop loop;
        std::uint32_t nextTicket = 1U;

        explicit ControlFixture(ControlConfig aConfig = {})
            : config(aConfig), loop(furnace, mailbox, config, MakePid())
        {
            Run(CYCLE);
            furnace.PressOn();
            Run(CYCLE);
        }

        static Pid::PidConfig MakePid()
        {
            Pid::PidConfig pid;
            pid.kp = 20.0F;
            pid.ki = 0.2F;
            pid.kd = 0.1F;
            pid.integralMin = -500.0F;
            pid.integralMax = 500.0F;
            return pid;
        }

        void Run(Millis aTime)
        {
            for (Millis time{0}; time < aTime; time += CYCLE)
            {
                loop.Cycle(CYCLE);
                furnace.Advance(CYCLE);
            }
        }

        /// Runs until the state is reached. Returns false after the limit
        bool RunUntil(State aState, Millis aLimit)
        {
            for (Millis time{0}; time < aLimit && Get().state != aState; time += CYCLE)
            {
                Run(CYCLE);
            }
            return Get().state == aState;
        }

        [[nodiscard]] Snapshot Get() const
        {
            return mailbox.GetSnapshot();
        }

        Result Send(Command aCommand)
        {
            aCommand.ticket = nextTicket++;
            REQUIRE(mailbox.Submit(aCommand));
            return PrivTakeReply(aCommand.ticket);
        }

        Result Send(CommandId anId)
        {
            Command command;
            command.id = anId;
            return Send(command);
        }

        Result SetTemp(float aTemp)
        {
            Command command;
            command.id = CommandId::SetTemp;
            command.targetTemp = aTemp;
            return Send(command);
        }

        Result Start()
        {
            return Send(CommandId::Start);
        }

        Result Jump(std::chrono::seconds aTime)
        {
            Command command;
            command.id = CommandId::Jump;
            command.seconds = static_cast<std::uint32_t>(aTime.count());
            return Send(command);
        }

        Result Configure(const ControlSettings& someSettings, const std::optional<Measurements>& someMeasurements = std::nullopt)
        {
            const std::uint32_t ticket = nextTicket++;
            REQUIRE(mailbox.SubmitSettings(ticket, someSettings, someMeasurements));
            return PrivTakeReply(ticket);
        }

        Result Load(const Furnace::Profile& aProfile)
        {
            const std::uint32_t ticket = nextTicket++;
            REQUIRE(mailbox.SubmitLoad(ticket, aProfile));
            return PrivTakeReply(ticket);
        }

        struct Segment
        {
            float target;
            int rampSeconds;
            int dwellSeconds;
        };

        static Furnace::Profile MakeProfile(const std::vector<Segment>& someSegments)
        {
            Furnace::Profile profile;
            profile.name = "test";
            for (const Segment& segment : someSegments)
            {
                Furnace::ProfileSegment item;
                item.target = segment.target;
                item.rampTime = std::chrono::seconds(segment.rampSeconds);
                item.dwellTime = std::chrono::seconds(segment.dwellSeconds);
                profile.segments.push_back(item);
            }
            return profile;
        }

        static Furnace::Profile TwoSegments()
        {
            return MakeProfile({{100.0F, 600, 300}, {150.0F, 600, 300}});
        }

    private:
        Result PrivTakeReply(std::uint32_t aTicket)
        {
            Run(CYCLE);
            Reply reply;
            REQUIRE(mailbox.TakeReply(reply));
            REQUIRE(reply.ticket == aTicket);
            return reply.result;
        }
    };
}

#endif
