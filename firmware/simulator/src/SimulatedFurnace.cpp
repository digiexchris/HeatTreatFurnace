#include "SimulatedFurnace.hpp"

#include <cmath>

namespace Simulator
{
    SimulatedFurnace::SimulatedFurnace()
    {
        myReadings.kilnTemp = Config::AMBIENT_TEMP;
        myReadings.caseTemp = Config::AMBIENT_TEMP;
        myReadings.isKilnValid = true;
        myReadings.isCaseValid = true;
    }

    HeatTreatFurnace::Control::Readings SimulatedFurnace::Read()
    {
        return myReadings;
    }

    void SimulatedFurnace::SetSsr(bool anIsOn)
    {
        mySsr = anIsOn;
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
            myReadings.isK1Closed = myK1 || PrivHas(SimulatedFault::K1StuckClosed);
        }
        myReadings.isK2Closed = myK2 || PrivHas(SimulatedFault::K2StuckClosed);
        myReadings.current = PrivIsPowered() ? Config::ELEMENT_CURRENT : 0.0f;

        const float heating = PrivIsPowered() ? Config::HEATER_POWER : 0.0f;
        const float loss = Config::COOLING_COEFFICIENT * (myKilnTemp - Config::AMBIENT_TEMP);
        myKilnTemp += (heating - loss) * seconds;

        // A failed reading keeps the last good value, and gets older
        myReadings.isKilnValid = !PrivHas(SimulatedFault::KilnThermocouple);
        myReadings.kilnAge = myReadings.isKilnValid ? Millis{0} : myReadings.kilnAge + anElapsed;
        if (myReadings.isKilnValid)
        {
            // A displaced thermocouple settles near room temperature
            const float seen = PrivHas(SimulatedFault::KilnThermocoupleDisplaced) ? Config::AMBIENT_TEMP : myKilnTemp;
            const bool isFollowing = seen == myKilnTemp && std::fabs(seen - myReadings.kilnTemp) < 5.0f;
            const float share = isFollowing ? 1.0f : seconds / Config::THERMOCOUPLE_TIME;
            myReadings.kilnTemp += (seen - myReadings.kilnTemp) * share;
        }

        myReadings.isCaseValid = !PrivHas(SimulatedFault::CaseThermocouple);
        myReadings.caseAge = myReadings.isCaseValid ? Millis{0} : myReadings.caseAge + anElapsed;
        if (myReadings.isCaseValid)
        {
            const float normal = Config::AMBIENT_TEMP + (myKilnTemp - Config::AMBIENT_TEMP) * Config::CASE_TEMP_FACTOR;
            myReadings.caseTemp = PrivHas(SimulatedFault::CaseOverheated) ? Config::OVERHEATED_CASE_TEMP : normal;
        }

        myRateTime += anElapsed;
        if (myRateTime >= std::chrono::minutes(1))
        {
            const float hours = static_cast<float>(myRateTime.count()) / 3600000.0f;
            myTempChange = (myReadings.kilnTemp - myRateStartTemp) / hours;
            myRateStartTemp = myReadings.kilnTemp;
            myRateTime = Millis{0};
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
