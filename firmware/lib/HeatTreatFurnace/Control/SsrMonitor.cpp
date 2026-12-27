#include "Control/SsrMonitor.hpp"

namespace HeatTreatFurnace::Control
{
    SsrMonitor::SsrMonitor(const ControlConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    void SsrMonitor::SetConfig(const ControlConfig& aConfig)
    {
        myConfig = aConfig;
        Reset();
    }

    FaultCode SsrMonitor::Update(const SsrStatus& aStatus, const CurrentLimits& aLimits, Millis anElapsed)
    {
        FaultCode fault = FaultCode::None;

        if (!myIsStarted)
        {
            // Measurements from before the heating started don't count, but the first new one does, however soon it comes
            constexpr Millis LONG_AGO{std::chrono::hours(1)};
            myOn = Kind{LONG_AGO, aStatus.onChecks, aStatus.switches, 0U};
            myOff = Kind{LONG_AGO, aStatus.offChecks, aStatus.switches, 0U};
            myIsStarted = true;
        }

        // Written so that a NaN current fails
        if (PrivIsDue(myOn, aStatus.onChecks, aStatus.switches, anElapsed))
        {
            const bool isTooMany = PrivCount(myOn, aStatus.onCurrent >= aLimits.minOn);
            fault = isTooMany ? FaultCode::NoHeatingCurrent : fault;
        }

        if (PrivIsDue(myOff, aStatus.offChecks, aStatus.switches, anElapsed))
        {
            const bool isTooMany = PrivCount(myOff, aStatus.offCurrent <= aLimits.maxOff);
            fault = isTooMany ? FaultCode::SsrStuckOn : fault;
        }

        return fault;
    }

    void SsrMonitor::Reset()
    {
        myIsStarted = false;
    }

    std::uint32_t SsrMonitor::GetFailureCount() const
    {
        return myFailureCount;
    }

    bool SsrMonitor::PrivIsDue(Kind& aKind, std::uint32_t aChecks, std::uint32_t aSwitches, Millis anElapsed)
    {
        constexpr Millis MIN_INTERVAL{1000}; // So that one disturbance can't fail several checks in a row
        constexpr Millis REPEAT_INTERVAL{5000}; // While the SSR stays on or off
        const Millis interval = (aSwitches == aKind.switches) ? REPEAT_INTERVAL : MIN_INTERVAL;
        const bool isNew = aChecks != aKind.checks;

        aKind.checks = aChecks;
        aKind.time += anElapsed;
        const bool isDue = isNew && (aKind.time.count() >= interval.count());

        if (isDue)
        {
            aKind.time = Millis{0};
            aKind.switches = aSwitches;
        }

        return isDue;
    }

    bool SsrMonitor::PrivCount(Kind& aKind, bool anIsGood)
    {
        constexpr std::uint32_t MAX_COUNT = 65535U;

        if (anIsGood)
        {
            aKind.failures = 0U;
        }
        else
        {
            const std::uint32_t failures = aKind.failures;
            const std::uint32_t count = myFailureCount;
            aKind.failures = (failures < MAX_COUNT) ? (failures + 1U) : MAX_COUNT;
            myFailureCount = (count < MAX_COUNT) ? (count + 1U) : MAX_COUNT;
        }

        return aKind.failures >= myConfig.ssrCheckFailLimit;
    }
}
