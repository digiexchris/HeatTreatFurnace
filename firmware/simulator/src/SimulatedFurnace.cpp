#include "SimulatedFurnace.hpp"

#include <algorithm>
#include <cmath>

namespace Simulator
{
    using ::Furnace::SimulatedCondition;
    using ::Furnace::SimulatedFault;

    SimulatedFurnace::SimulatedFurnace()
    {
        std::ranges::transform(Config::CONDITIONS, myConditions.begin(), &Config::Condition::normal);
        myKilnTemp = GetCondition(SimulatedCondition::RoomTemp);
        myReadings.kilnTemp = myKilnTemp;
        myReadings.caseTemp = myKilnTemp;
        myReadings.boardTemp = myKilnTemp + Config::BOARD_WARMTH;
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
            mySsrChanges.emplace_back(myNow + PrivGetDelay(SimulatedCondition::SsrDelay), mySsrInput);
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

    void SimulatedFurnace::PrivMoveContactors(Millis anElapsed)
    {
        const bool isChattering = PrivHas(SimulatedFault::LidSwitchChattering) && (std::chrono::duration_cast<Millis>(myNow) / Config::LID_CHATTER) % 2 != 0;
        const bool isSwitchClosed = !myIsLidOpen && !isChattering;
        myReadings.isLidClosed = isSwitchClosed && !PrivHas(SimulatedFault::LidSwitchDisconnected);

        const bool isK1Coil = myK1 && isSwitchClosed && !PrivHas(SimulatedFault::LidContactsDisagree);
        myK1Time = isK1Coil == myK1Coil ? myK1Time + anElapsed : Millis{0};
        myK1Coil = isK1Coil;
        if (myK1Time >= PrivGetDelay(SimulatedCondition::K1Delay))
        {
            myReadings.isK1Closed = myK1Coil;
        }
        myReadings.isK1Closed = myReadings.isK1Closed || PrivHas(SimulatedFault::K1StuckClosed);

        myK2Time += anElapsed;
        if (myK2Time >= PrivGetDelay(SimulatedCondition::K2Delay))
        {
            myReadings.isK2Closed = myK2Coil;
        }
        myReadings.isK2Closed = myReadings.isK2Closed || PrivHas(SimulatedFault::K2StuckClosed);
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
        return PrivGetElementCurrent() * std::sqrt(static_cast<float>(count) / static_cast<float>(myHalfCycles.size()));
    }

    void SimulatedFurnace::SetK1(bool anIsClosed)
    {
        myK1 = anIsClosed;
    }

    void SimulatedFurnace::SetK2Hold(bool anIsHeld)
    {
        myK2Hold = anIsHeld;
        PrivSwitchK2(myK2Coil && anIsHeld);
    }

    void SimulatedFurnace::PulseWatchdog()
    {
        // The watchdog is hardware that only matters when the firmware hangs
    }

    void SimulatedFurnace::PressButton(bool anIsOn)
    {
        PrivSwitchK2(anIsOn && myK2Hold);
    }

    void SimulatedFurnace::PrivSwitchK2(bool anIsOn)
    {
        myK2Time = anIsOn == myK2Coil ? myK2Time : Millis{0};
        myK2Coil = anIsOn;
    }

    void SimulatedFurnace::SetLid(bool anIsOpen)
    {
        myIsLidOpen = anIsOpen;
    }

    void SimulatedFurnace::SetCondition(SimulatedCondition aCondition, float aValue)
    {
        const auto index = static_cast<size_t>(aCondition);
        if (index < myConditions.size() && std::isfinite(aValue))
        {
            myConditions[index] = std::clamp(aValue, Config::CONDITIONS[index].lowest, Config::CONDITIONS[index].highest);
        }
    }

    void SimulatedFurnace::SetFault(::Furnace::SimulatedFault aFault, bool anIsActive)
    {
        const uint32_t bit = 1U << static_cast<uint32_t>(aFault);
        myFaults = anIsActive ? (myFaults | bit) : (myFaults & ~bit);
    }

    void SimulatedFurnace::Advance(Millis anElapsed)
    {
        const float seconds = static_cast<float>(anElapsed.count()) / 1000.0f;
        const float room = GetCondition(SimulatedCondition::RoomTemp);
        PrivMoveContactors(anElapsed);

        const std::chrono::nanoseconds end = myNow + anElapsed;
        myPoweredTime = std::chrono::nanoseconds{0};
        while (myNow < end)
        {
            const auto next = std::max(myNow, std::min({myNextCrossing, myNextTimer, mySsrChanges.empty() ? end : mySsrChanges.front().first, end}));
            // A contactor cuts the current at once, even between crossings
            myIsConducting = myIsConducting && myReadings.isK1Closed && myReadings.isK2Closed;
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

        // A volt less is also an amp less
        const float voltage = GetCondition(SimulatedCondition::LineVoltage) / 100.0f;
        const float power = GetCondition(SimulatedCondition::HeaterPower) / 100.0f * voltage * PrivGetElementCurrent() / Config::ELEMENT_CURRENT;
        const float share = seconds > 0.0f ? std::chrono::duration<float>(myPoweredTime).count() / seconds : 0.0f;
        const float cooling = Config::COOLING_COEFFICIENT * (myIsLidOpen ? Config::OPEN_LID_COOLING : 1.0f);
        const float loss = cooling * (myKilnTemp - room);
        myKilnTemp += (Config::HEATER_POWER * power * share - loss) * seconds / (GetCondition(SimulatedCondition::HeatCapacity) / 100.0f);

        // A failed reading keeps the last good value, and gets older
        myReadings.isKilnValid = !PrivHas(SimulatedFault::KilnThermocouple);
        myReadings.kilnError = myReadings.isKilnValid ? HeatTreatFurnace::Control::SensorError::None : HeatTreatFurnace::Control::SensorError::OpenCircuit;
        myReadings.kilnAge = myReadings.isKilnValid ? Millis{0} : myReadings.kilnAge + anElapsed;
        if (myReadings.isKilnValid)
        {
            // A displaced thermocouple settles near room temperature
            const float seen = PrivHas(SimulatedFault::KilnThermocoupleDisplaced) ? room : myKilnTemp;
            const bool isFollowing = seen == myKilnTemp && std::fabs(seen - myReadings.kilnTemp) < 5.0f;
            const float follow = isFollowing ? 1.0f : seconds / Config::THERMOCOUPLE_TIME;
            myReadings.kilnTemp += (seen - myReadings.kilnTemp) * follow;
        }

        const float normal = room + (myKilnTemp - room) * Config::CASE_TEMP_FACTOR;
        myReadings.boardTemp = room + Config::BOARD_WARMTH + (normal - room) * Config::BOARD_TEMP_FACTOR;

        myReadings.isCaseValid = !PrivHas(SimulatedFault::CaseThermocouple);
        myReadings.caseError = myReadings.isCaseValid ? HeatTreatFurnace::Control::SensorError::None : HeatTreatFurnace::Control::SensorError::OpenCircuit;
        myReadings.caseAge = myReadings.isCaseValid ? Millis{0} : myReadings.caseAge + anElapsed;
        if (myReadings.isCaseValid)
        {
            myReadings.caseTemp = PrivHas(SimulatedFault::CaseOverheated) ? Config::OVERHEATED_CASE_TEMP : normal;
        }
    }

    bool SimulatedFurnace::PrivIsPowered() const
    {
        const bool isSsrOn = mySsr || PrivHas(SimulatedFault::SsrStuckOn);
        return isSsrOn && myReadings.isK1Closed && myReadings.isK2Closed && !PrivHas(SimulatedFault::ElementFailed);
    }

    Millis SimulatedFurnace::PrivGetDelay(SimulatedCondition aCondition) const
    {
        return Millis{std::lround(GetCondition(aCondition))};
    }

    float SimulatedFurnace::PrivGetElementCurrent() const
    {
        constexpr auto LAST = static_cast<float>(Config::ELEMENT_RESISTANCE.size() - 1);
        const float place = std::clamp(myKilnTemp / Config::ELEMENT_RESISTANCE_STEP, 0.0f, LAST);
        const auto below = static_cast<size_t>(place);
        const size_t above = std::min(below + 1, Config::ELEMENT_RESISTANCE.size() - 1);
        const float resistance = std::lerp(Config::ELEMENT_RESISTANCE[below], Config::ELEMENT_RESISTANCE[above], place - static_cast<float>(below));
        const float wear = 1.0f - GetCondition(SimulatedCondition::ElementWear) / 100.0f;
        return Config::ELEMENT_CURRENT * GetCondition(SimulatedCondition::LineVoltage) / 100.0f * wear / resistance;
    }

    bool SimulatedFurnace::PrivHas(::Furnace::SimulatedFault aFault) const
    {
        return (myFaults & (1U << static_cast<uint32_t>(aFault))) != 0U;
    }
}
