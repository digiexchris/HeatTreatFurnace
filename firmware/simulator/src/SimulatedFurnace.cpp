#include "SimulatedFurnace.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace Simulator
{
    using ::Furnace::SimulatedCondition;
    using ::Furnace::SimulatedFault;
    using FurnaceBench::Condition;
    using FurnaceBench::Fault;

    static_assert(static_cast<int>(SimulatedCondition::K2Delay) == static_cast<int>(Condition::K2Delay));

    SimulatedFurnace::SimulatedFurnace()
    {
        myReadings.kilnTemp = static_cast<float>(myModel.GetKilnProbeTemp());
        myReadings.caseTemp = static_cast<float>(myModel.GetCaseTemp());
        myReadings.boardTemp = static_cast<float>(myModel.GetBoardTemp());
        myReadings.isKilnValid = true;
        myReadings.isCaseValid = true;
        myReadings.isLidClosed = true;
    }

    HeatTreatFurnace::Control::Readings SimulatedFurnace::Read()
    {
        HeatTreatFurnace::Control::Readings readings = myReadings;
        readings.peakCurrent = myPeakCurrent;
        readings.ssr = mySsrTimer.GetStatus();
        readings.ssr.onChecks = myMeasured.onChecks;
        readings.ssr.offChecks = myMeasured.offChecks;
        readings.ssr.onCurrent = myMeasured.onCurrent;
        readings.ssr.offCurrent = myMeasured.offCurrent;
        myPeakCurrent = readings.current;
        return readings;
    }

    void SimulatedFurnace::SetSsr(const HeatTreatFurnace::Control::SsrCommand& aCommand)
    {
        mySsrTimer.Set(aCommand, std::chrono::duration_cast<Micros>(myNow));
        PrivRunTimer();
    }

    void SimulatedFurnace::PrivRunTimer()
    {
        const auto step = mySsrTimer.Update(std::chrono::duration_cast<Micros>(myNow));
        myNextTimer = step.next;
        if (step.isMeasurementDue)
        {
            (step.isMeasurementOn ? myMeasured.onCurrent : myMeasured.offCurrent) = PrivGetCurrent();
            ++(step.isMeasurementOn ? myMeasured.onChecks : myMeasured.offChecks);
        }
        if (step.isOn != mySsrInput)
        {
            mySsrInput = step.isOn;
            mySsrChanges.emplace_back(myNow + myModel.GetDelay(Condition::SsrDelay), mySsrInput);
        }
        PrivMoveSsr();
    }

    void SimulatedFurnace::PrivMoveSsr()
    {
        while (!mySsrChanges.empty() && mySsrChanges.front().first <= myNow)
        {
            mySsr = mySsrChanges.front().second;
            mySsrChanges.pop_front();
        }
    }

    void SimulatedFurnace::PrivCrossZero()
    {
        myHalfCycles[myHalfCycle] = myIsConducting;
        myHalfCycle = (myHalfCycle + 1) % myHalfCycles.size();
        myPeakCurrent = std::max(myPeakCurrent, PrivGetCurrent());
        if (myIsConducting)
        {
            myReadings.mainsCycle = std::chrono::duration_cast<Micros>(Config::HALF_MAINS_CYCLE * 2);
        }
        myIsConducting = PrivIsPowered();
        myNextCrossing += Config::HALF_MAINS_CYCLE;
    }

    float SimulatedFurnace::PrivGetCurrent() const
    {
        const auto count = std::count(myHalfCycles.begin(), myHalfCycles.end(), true);
        return static_cast<float>(myModel.GetElementCurrent()) * std::sqrt(static_cast<float>(count) / static_cast<float>(myHalfCycles.size()));
    }

    void SimulatedFurnace::SetK1(bool anIsClosed)
    {
        myCoils.k1 = anIsClosed;
    }

    void SimulatedFurnace::SetK2Hold(bool anIsHeld)
    {
        myCoils.k2Hold = anIsHeld;
    }

    void SimulatedFurnace::PulseWatchdog()
    {
        // The watchdog is hardware that only matters when the firmware hangs
    }

    void SimulatedFurnace::PressButton(bool anIsOn)
    {
        anIsOn ? myModel.PressOn() : myModel.PressOff();
    }

    void SimulatedFurnace::SetLid(bool anIsOpen)
    {
        myModel.SetLid(anIsOpen);
    }

    void SimulatedFurnace::SetCondition(SimulatedCondition aCondition, float aValue)
    {
        if (static_cast<size_t>(aCondition) < Config::CONDITION_COUNT)
        {
            myModel.SetCondition(static_cast<Condition>(aCondition), static_cast<double>(aValue));
        }
    }

    float SimulatedFurnace::GetCondition(SimulatedCondition aCondition) const
    {
        return static_cast<float>(myModel.GetCondition(static_cast<Condition>(aCondition)));
    }

    void SimulatedFurnace::SetFault(::Furnace::SimulatedFault aFault, bool anIsActive)
    {
        const uint32_t bit = 1U << static_cast<uint32_t>(aFault);
        myFaults = anIsActive ? (myFaults | bit) : (myFaults & ~bit);

        // Thermocouple failures and the stuck button aren't here, because only the readings show them
        switch (aFault)
        {
            case SimulatedFault::CaseOverheated:
                myModel.HoldCaseTemp(anIsActive ? std::optional(Config::OVERHEATED_CASE_TEMP) : std::nullopt);
                break;
            case SimulatedFault::SsrStuckOn: myModel.SetFault(Fault::SsrStuckOn, anIsActive); break;
            case SimulatedFault::K1StuckClosed: myModel.SetFault(Fault::K1StuckClosed, anIsActive); break;
            case SimulatedFault::K2StuckClosed: myModel.SetFault(Fault::K2StuckClosed, anIsActive); break;
            case SimulatedFault::ElementFailed: myModel.SetFault(Fault::ElementFailed, anIsActive); break;
            case SimulatedFault::KilnThermocoupleDisplaced: myModel.SetFault(Fault::KilnProbeOutOfPlace, anIsActive); break;
            case SimulatedFault::LidSwitchChattering: myModel.SetFault(Fault::LidSwitchChattering, anIsActive); break;
            case SimulatedFault::LidSwitchDisconnected: myModel.SetFault(Fault::LidSwitchDisconnected, anIsActive); break;
            case SimulatedFault::LidContactsDisagree: myModel.SetFault(Fault::LidContactsDisagree, anIsActive); break;
            default: break;
        }
    }

    void SimulatedFurnace::Advance(Millis anElapsed)
    {
        myModel.Switch(anElapsed, myCoils);
        myReadings.isK1Closed = myModel.IsK1FeedbackClosed();
        myReadings.isK2Closed = myModel.IsK2FeedbackClosed();
        myReadings.isLidClosed = myModel.IsLidFeedbackClosed();

        const std::chrono::nanoseconds end = myNow + anElapsed;
        myPoweredTime = std::chrono::nanoseconds{0};
        while (myNow < end)
        {
            const auto next = std::max(myNow, std::min({myNextCrossing, myNextTimer, mySsrChanges.empty() ? end : mySsrChanges.front().first, end}));
            // A contactor cuts the current at once, even between crossings
            myIsConducting = myIsConducting && myModel.CanConduct();
            myPoweredTime += myIsConducting ? next - myNow : std::chrono::nanoseconds{0};
            myNow = next;
            if (myNow >= myNextTimer)
            {
                PrivRunTimer();
            }
            PrivMoveSsr();
            if (myNow >= myNextCrossing)
            {
                PrivCrossZero();
            }
        }
        myReadings.current = PrivGetCurrent();

        const double share = anElapsed > Millis{0} ? std::chrono::duration<double>(myPoweredTime) / std::chrono::duration<double>(anElapsed) : 0.0;
        myModel.Heat(anElapsed, share);

        // A failed reading keeps the last good value, and gets older
        myReadings.isKilnValid = !PrivHas(SimulatedFault::KilnThermocouple);
        myReadings.kilnError = myReadings.isKilnValid ? HeatTreatFurnace::Control::SensorError::None : HeatTreatFurnace::Control::SensorError::OpenCircuit;
        myReadings.kilnAge = myReadings.isKilnValid ? Millis{0} : myReadings.kilnAge + anElapsed;
        if (myReadings.isKilnValid)
        {
            myReadings.kilnTemp = static_cast<float>(myModel.GetKilnProbeTemp());
        }

        myReadings.boardTemp = static_cast<float>(myModel.GetBoardTemp());
        myReadings.stuckButton = PrivHas(SimulatedFault::StartButtonStuck) ? HeatTreatFurnace::Control::StuckButton::Start
                                                                           : HeatTreatFurnace::Control::StuckButton::None;

        myReadings.isCaseValid = !PrivHas(SimulatedFault::CaseThermocouple);
        myReadings.caseError = myReadings.isCaseValid ? HeatTreatFurnace::Control::SensorError::None : HeatTreatFurnace::Control::SensorError::OpenCircuit;
        myReadings.caseAge = myReadings.isCaseValid ? Millis{0} : myReadings.caseAge + anElapsed;
        if (myReadings.isCaseValid)
        {
            myReadings.caseTemp = static_cast<float>(myModel.GetCaseTemp());
        }
    }

    bool SimulatedFurnace::PrivIsPowered() const
    {
        return (mySsr || myModel.Has(Fault::SsrStuckOn)) && myModel.CanConduct();
    }

    bool SimulatedFurnace::PrivHas(::Furnace::SimulatedFault aFault) const
    {
        return (myFaults & (1U << static_cast<uint32_t>(aFault))) != 0U;
    }
}
