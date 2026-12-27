#include "SimulatedFurnace.hpp"

#include <algorithm>
#include <cmath>

namespace Simulator
{
    SimulatedFurnace::SimulatedFurnace()
    {
        myReadings.kilnTemp = Config::AMBIENT_TEMP;
        myReadings.caseTemp = Config::AMBIENT_TEMP;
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
        mySsr = step.isOn;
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
        return Config::ELEMENT_CURRENT * std::sqrt(static_cast<float>(count) / static_cast<float>(myHalfCycles.size()));
    }

    void SimulatedFurnace::SetK1(bool anIsClosed)
    {
        if (anIsClosed != myK1)
        {
            myK1 = anIsClosed;
            myK1Time = Millis{0};
        }
    }

    void SimulatedFurnace::SetK2Hold(bool anIsHeld)
    {
        myK2Hold = anIsHeld;
        myK2 = myK2 && anIsHeld;
    }

    void SimulatedFurnace::PulseWatchdog()
    {
        // The watchdog is hardware that only matters when the firmware hangs
    }

    void SimulatedFurnace::PressButton(bool anIsOn)
    {
        myK2 = anIsOn && myK2Hold;
    }

    void SimulatedFurnace::SetLid(bool anIsOpen)
    {
        myReadings.isLidClosed = !anIsOpen;
        myK1Time = Millis{0};
    }

    void SimulatedFurnace::SetFault(::Furnace::SimulatedFault aFault, bool anIsActive)
    {
        const uint32_t bit = 1U << static_cast<uint32_t>(aFault);
        myFaults = anIsActive ? (myFaults | bit) : (myFaults & ~bit);
    }

    void SimulatedFurnace::Advance(Millis anElapsed)
    {
        using ::Furnace::SimulatedFault;
        const float seconds = static_cast<float>(anElapsed.count()) / 1000.0f;

        myK1Time += anElapsed;
        if (myK1Time >= Config::CONTACTOR_DELAY || PrivHas(SimulatedFault::K1StuckClosed))
        {
            myReadings.isK1Closed = (myK1 && myReadings.isLidClosed) || PrivHas(SimulatedFault::K1StuckClosed);
        }
        myReadings.isK2Closed = myK2 || PrivHas(SimulatedFault::K2StuckClosed);

        const std::chrono::nanoseconds end = myNow + anElapsed;
        myPoweredTime = std::chrono::nanoseconds{0};
        while (myNow < end)
        {
            const auto next = std::max(myNow, std::min({myNextCrossing, myNextTimer, end}));
            // A contactor cuts the current at once, even between crossings
            myIsConducting = myIsConducting && myReadings.isK1Closed && myReadings.isK2Closed;
            myPoweredTime += myIsConducting ? next - myNow : std::chrono::nanoseconds{0};
            myNow = next;
            if (myNow >= myNextTimer)
            {
                PrivRunTimer();
            }
            if (myNow >= myNextCrossing)
            {
                PrivCrossZero();
            }
        }
        myReadings.current = PrivGetCurrent();

        const float heating = seconds > 0.0f ? Config::HEATER_POWER * std::chrono::duration<float>(myPoweredTime).count() / seconds : 0.0f;
        const float cooling = Config::COOLING_COEFFICIENT * (myReadings.isLidClosed ? 1.0f : Config::OPEN_LID_COOLING);
        const float loss = cooling * (myKilnTemp - Config::AMBIENT_TEMP);
        myKilnTemp += (heating - loss) * seconds;

        // A failed reading keeps the last good value, and gets older
        myReadings.isKilnValid = !PrivHas(SimulatedFault::KilnThermocouple);
        myReadings.kilnError = myReadings.isKilnValid ? HeatTreatFurnace::Control::SensorError::None : HeatTreatFurnace::Control::SensorError::OpenCircuit;
        myReadings.kilnAge = myReadings.isKilnValid ? Millis{0} : myReadings.kilnAge + anElapsed;
        if (myReadings.isKilnValid)
        {
            // A displaced thermocouple settles near room temperature
            const float seen = PrivHas(SimulatedFault::KilnThermocoupleDisplaced) ? Config::AMBIENT_TEMP : myKilnTemp;
            const bool isFollowing = seen == myKilnTemp && std::fabs(seen - myReadings.kilnTemp) < 5.0f;
            const float share = isFollowing ? 1.0f : seconds / Config::THERMOCOUPLE_TIME;
            myReadings.kilnTemp += (seen - myReadings.kilnTemp) * share;
        }

        const float normal = Config::AMBIENT_TEMP + (myKilnTemp - Config::AMBIENT_TEMP) * Config::CASE_TEMP_FACTOR;
        myReadings.boardTemp = Config::AMBIENT_TEMP + Config::BOARD_WARMTH + (normal - Config::AMBIENT_TEMP) * Config::BOARD_TEMP_FACTOR;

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
        using ::Furnace::SimulatedFault;
        const bool isSsrOn = mySsr || PrivHas(SimulatedFault::SsrStuckOn);
        return isSsrOn && myReadings.isK1Closed && myReadings.isK2Closed && !PrivHas(SimulatedFault::ElementFailed);
    }

    bool SimulatedFurnace::PrivHas(::Furnace::SimulatedFault aFault) const
    {
        return (myFaults & (1U << static_cast<uint32_t>(aFault))) != 0U;
    }
}
