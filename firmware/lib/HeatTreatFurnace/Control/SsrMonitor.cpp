#include "Control/SsrMonitor.hpp"

namespace HeatTreatFurnace::Control
{
    SsrMonitor::SsrMonitor(const ControlConfig& aConfig)
        : myConfig(aConfig),
          myNextCheck(aConfig.ssrSettleTime)
    {
    }

    void SsrMonitor::SetConfig(const ControlConfig& aConfig)
    {
        myConfig = aConfig;
        Reset();
    }

    FaultCode SsrMonitor::Update(float aCurrent, bool anIsSsrOn, const CurrentLimits& aLimits, Millis anElapsed)
    {
        FaultCode fault = FaultCode::None;

        if (anIsSsrOn != myIsOn)
        {
            myIsOn = anIsSsrOn;
            myTime = Millis{0};
            myNextCheck = myConfig.ssrSettleTime;
        }

        // A pulse that ends before the check is due is too short to judge, so it's skipped
        myTime += anElapsed;
        if (myTime.count() > myNextCheck.count())
        {
            fault = PrivCheck(aCurrent, aLimits);
            myNextCheck = myTime + myConfig.ssrWindow;
        }

        return fault;
    }

    void SsrMonitor::Reset()
    {
        myOnFailures = 0U;
        myOffFailures = 0U;
        myTime = Millis{0};
        myNextCheck = myConfig.ssrSettleTime;
        myIsOn = false;
    }

    std::uint32_t SsrMonitor::GetFailureCount() const
    {
        return myFailureCount;
    }

    FaultCode SsrMonitor::PrivCheck(float aCurrent, const CurrentLimits& aLimits)
    {
        constexpr std::uint32_t MAX_COUNT = 65535U;
        FaultCode fault = FaultCode::None;

        // Written so that a NaN current fails
        const bool isGood = myIsOn ? (aCurrent >= aLimits.minOn) : (aCurrent <= aLimits.maxOff);
        const std::uint32_t before = myIsOn ? myOnFailures : myOffFailures;
        std::uint32_t failures = 0U;

        if (!isGood)
        {
            failures = (before < MAX_COUNT) ? (before + 1U) : MAX_COUNT;

            const std::uint32_t count = myFailureCount;
            if (count < MAX_COUNT)
            {
                myFailureCount = count + 1U;
            }

            if (failures >= myConfig.ssrCheckFailLimit)
            {
                fault = myIsOn ? FaultCode::NoHeatingCurrent : FaultCode::SsrStuckOn;
            }
        }

        if (myIsOn)
        {
            myOnFailures = failures;
        }
        else
        {
            myOffFailures = failures;
        }

        return fault;
    }
}
