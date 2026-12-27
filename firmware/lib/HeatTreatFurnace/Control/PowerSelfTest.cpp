#include "Control/PowerSelfTest.hpp"

#include <algorithm>

namespace HeatTreatFurnace::Control
{
    PowerSelfTest::PowerSelfTest(const ControlConfig& aConfig)
        : myConfig(aConfig)
    {
    }

    void PowerSelfTest::Update(const Readings& aReadings, const PowerRequest& anOutputs, const CurrentLimits& aLimits, Millis anElapsed)
    {
        if (myStep == Step::Idle)
        {
            myStep = Step::AllOff;
            myStepTime = Millis{0};
        }
        else if ((myStep != Step::Passed) && (myStep != Step::Failed))
        {
            const PowerRequest request = GetRequest();
            const bool isApplied = (request.closeK1 == anOutputs.closeK1) && (request.ssr.mode == anOutputs.ssr.mode);
            myStepTime = isApplied ? (myStepTime + anElapsed) : Millis{0};
            if (myStepTime.count() >= PrivGetSettleTime().count())
            {
                PrivFinishStep(aReadings, aLimits);
            }
        }
        else
        {
            // Finished: keeps its result until reset
        }
    }

    void PowerSelfTest::Reset()
    {
        myStep = Step::Idle;
        myStepTime = Millis{0};
        myFault = FaultCode::None;
    }

    PowerSelfTest::Step PowerSelfTest::GetStep() const
    {
        return myStep;
    }

    std::uint8_t PowerSelfTest::GetNumber(Step aStep)
    {
        std::uint8_t number = 0U;

        switch (aStep)
        {
        case Step::AllOff:
            number = 1U;
            break;
        case Step::K1Blocks:
        case Step::SsrOffBeforeK1:
            number = 2U;
            break;
        case Step::SsrBlocks:
            number = 3U;
            break;
        case Step::Heats:
            number = 4U;
            break;
        case Step::Idle:
        case Step::Passed:
        case Step::Failed:
        default:
            break;
        }

        return number;
    }

    FaultCode PowerSelfTest::GetFault() const
    {
        return myFault;
    }

    PowerRequest PowerSelfTest::GetRequest() const
    {
        PowerRequest request;
        request.closeK1 = (myStep == Step::SsrBlocks) || (myStep == Step::Heats) || (myStep == Step::Passed);
        request.ssr.mode = ((myStep == Step::K1Blocks) || (myStep == Step::Heats)) ? SsrMode::On : SsrMode::Off;
        return request;
    }

    void PowerSelfTest::PrivFinishStep(const Readings& aReadings, const CurrentLimits& aLimits)
    {
        const bool hasCurrent = aReadings.current > aLimits.maxOff;
        FaultCode fault = FaultCode::None;
        Step next = Step::Failed;

        switch (myStep)
        {
        case Step::AllOff:
            // The sensor's zero is measured after this step, so only real element current counts
            if (aReadings.current >= myConfig.minOnCurrent)
            {
                fault = FaultCode::K1NotBlocking;
            }
            else if (aReadings.isK1Closed)
            {
                fault = FaultCode::K1DidNotOpen;
            }
            else
            {
                next = Step::K1Blocks;
            }
            break;
        case Step::K1Blocks:
            fault = hasCurrent ? FaultCode::K1NotBlocking : FaultCode::None;
            next = Step::SsrOffBeforeK1;
            break;
        case Step::SsrOffBeforeK1:
            next = Step::SsrBlocks;
            break;
        case Step::SsrBlocks:
            if (hasCurrent)
            {
                fault = FaultCode::SsrStuckOn;
            }
            else if (!aReadings.isK1Closed)
            {
                fault = FaultCode::K1DidNotClose;
            }
            else
            {
                next = Step::Heats;
            }
            break;
        case Step::Heats:
            if (aReadings.current > aLimits.maxOn)
            {
                fault = FaultCode::CurrentTooHigh;
            }
            else if (aReadings.current < aLimits.minOn)
            {
                fault = FaultCode::NoHeatingCurrent;
            }
            else
            {
                next = Step::Passed;
            }
            break;
        case Step::Idle:
        case Step::Passed:
        case Step::Failed:
        default:
            next = myStep;
            break;
        }

        PrivFinish(fault, next);
    }

    void PowerSelfTest::PrivFinish(FaultCode aFault, Step aNextStep)
    {
        myFault = aFault;
        myStep = (aFault == FaultCode::None) ? aNextStep : Step::Failed;
        myStepTime = Millis{0};
    }

    Millis PowerSelfTest::PrivGetSettleTime() const
    {
        Millis settleTime = myConfig.ssrSwitchTime + CURRENT_MEASURING_TIME;

        if ((myStep == Step::AllOff) || (myStep == Step::SsrBlocks))
        {
            settleTime = std::max(settleTime, myConfig.contactorSettleTime);
        }

        return settleTime;
    }
}
