#include "Control/SsrTimer.hpp"

#include <algorithm>

namespace HeatTreatFurnace::Control
{
    namespace
    {
        constexpr std::int64_t MEASURED_CYCLES = 2;
    }

    void SsrTimer::Set(const SsrCommand& aCommand, Micros aNow)
    {
        if ((aCommand.mode != myCommand.mode) && (aCommand.mode == SsrMode::Regulate))
        {
            myIsInWindow = false;
            myOwed = Heat{0};
            myLastOnCheck = aNow;
            myLastOffCheck = aNow;
        }

        myCommand = aCommand;
        myAllowedUntil = aNow + std::chrono::duration_cast<Micros>(aCommand.permission);
    }

    SsrTimer::Step SsrTimer::Update(Micros aNow)
    {
        constexpr Micros MEASUREMENT_INTERVAL{1'000'000}; // While the SSR stays on or off
        constexpr Micros PERMISSION_INTERVAL{10'000}; // How often to look for the control loop's permission while on
        Step step;

        const Micros elapsed = aNow - myLastUpdate;
        myLastUpdate = aNow;
        if (myStatus.isOn)
        {
            myStatus.onTime += elapsed;
        }

        // Before any switching, because a measurement can end at the moment the pulse does
        if (aNow.count() >= myNextMeasurement.count())
        {
            step.isMeasurementDue = true;
            step.isMeasurementOn = myStatus.isOn;
            Micros& lastCheck = myStatus.isOn ? myLastOnCheck : myLastOffCheck;
            lastCheck = aNow;
            myNextMeasurement = aNow + MEASUREMENT_INTERVAL;
        }

        const bool isAllowed = aNow.count() < myAllowedUntil.count();
        bool isWanted = false;

        if (!isAllowed)
        {
            myIsInWindow = false;
        }
        else if (myCommand.mode == SsrMode::Regulate)
        {
            if ((!myIsInWindow) || (aNow.count() >= myWindowEnd.count()))
            {
                PrivPlanWindow(aNow);
            }
            isWanted = aNow.count() < myPulseEnd.count();
        }
        else
        {
            isWanted = myCommand.mode == SsrMode::On;
        }

        PrivSwitch(isWanted, aNow);

        step.isOn = myStatus.isOn;
        step.next = std::min(myNextMeasurement, aNow + MEASUREMENT_INTERVAL);
        if (myStatus.isOn)
        {
            step.next = std::min(step.next, aNow + PERMISSION_INTERVAL);
        }
        if (myIsInWindow && (myCommand.mode == SsrMode::Regulate))
        {
            step.next = std::min(step.next, myStatus.isOn ? myPulseEnd : myWindowEnd);
        }

        return step;
    }

    SsrStatus SsrTimer::GetStatus() const
    {
        return myStatus;
    }

    void SsrTimer::PrivPlanWindow(Micros aNow)
    {
        constexpr Micros MAX_CHECK_INTERVAL{5'000'000};
        const Micros cycle = std::max(myCommand.mainsCycle, Micros{1});
        constexpr std::int32_t NO_POWER = 0;
        const std::int32_t power = std::clamp(myCommand.power, NO_POWER, SsrCommand::FULL_POWER);
        const Micros checkTime = cycle * ((PrivGetCheckTime() + cycle - Micros{1}) / cycle);
        const Micros window = cycle * std::max<std::int64_t>((std::chrono::duration_cast<Micros>(myCommand.window) + (cycle / 2)) / cycle, 1);
        const Heat owedBefore = myOwed;

        if (myIsInWindow)
        {
            myStatus.windows = NextCount(myStatus.windows);
            myStatus.windowsTime += aNow - myWindowStart;
            myStatus.windowsOnTime = myStatus.onTime;
        }

        // A check waits until the last one has been paid back, or checks alone could add up to more than the power
        const bool canCheck = (power > 0) && (power < SsrCommand::FULL_POWER);
        const Micros sinceOnCheck = aNow - myLastOnCheck;
        const Micros sinceOffCheck = aNow - myLastOffCheck;
        const bool isOnCheckDue = canCheck && (owedBefore.count() >= 0) && (sinceOnCheck.count() >= MAX_CHECK_INTERVAL.count());
        const bool isOffCheckDue = canCheck && (owedBefore.count() < Heat(cycle).count()) && (sinceOffCheck.count() >= MAX_CHECK_INTERVAL.count());

        Micros length = window;
        Heat owed = owedBefore + (Heat{length.count()} * power);
        Micros pulse = cycle * std::clamp<std::int64_t>(owed / Heat(cycle), 0, length / cycle);

        if (power == 0)
        {
            // Anything saved up isn't worth heating for, but time taken in advance is still owed
            pulse = Micros{0};
            owed = std::min(owedBefore, Heat{0});
        }
        else if (isOnCheckDue && (pulse.count() < checkTime.count()))
        {
            length = std::max(window, checkTime);
            pulse = checkTime;
            owed = owedBefore + (Heat{length.count()} * power);
        }
        else if (isOffCheckDue && ((length - pulse).count() < checkTime.count()))
        {
            length = std::max(window, checkTime);
            pulse = length - checkTime;
            owed = owedBefore + (Heat{length.count()} * power);
        }
        else
        {
            // An ordinary window
        }

        const Heat mostOwed = checkTime + cycle;
        myOwed = std::clamp(owed - Heat(pulse), -mostOwed, mostOwed);
        myWindowStart = aNow;
        myPulseEnd = aNow + pulse;
        myWindowEnd = aNow + length;
        myIsInWindow = true;
    }

    void SsrTimer::PrivSwitch(bool anIsOn, Micros aNow)
    {
        if (anIsOn != myStatus.isOn)
        {
            myStatus.isOn = anIsOn;
            myStatus.switches = NextCount(myStatus.switches);
            myNextMeasurement = aNow + PrivGetCheckTime();
        }
    }

    Micros SsrTimer::PrivGetCheckTime() const
    {
        return std::chrono::duration_cast<Micros>(myCommand.switchTime) + (myCommand.mainsCycle * MEASURED_CYCLES);
    }
}
