#include "FurnaceBench/FurnaceModel.hpp"

#include <algorithm>
#include <cmath>

namespace FurnaceBench
{
    namespace
    {
        // Full power levels off at about 1450 C
        constexpr double HEATER_RATE = 0.5; ///< Degrees per second at full power, before losses
        constexpr double COOLING_RATE = 0.00035; ///< Degrees per second lost for each degree above the room
        constexpr double OPEN_LID_COOLING = 8.0; ///< Times faster than with the lid closed
        constexpr double CASE_SHARE = 0.03; ///< Case temperature above the room, as a share of the kiln's
        constexpr double BOARD_WARMTH = 5.0; ///< Above the room, from its own electronics
        constexpr double BOARD_SHARE = 0.6; ///< The board is near the case, and gets this share of its warmth
        constexpr double PROBE_TIME = 10.0; ///< Seconds for a thermocouple to settle after being moved
        constexpr Millis LID_CHATTER{300}; ///< Between changes of a chattering lid switch
        constexpr Millis PRESS_TIME{200}; ///< How long a press of ON lasts

        /// Resistance of Kanthal A-1 compared with cold, at every 100 C from 0 to 1400. From its datasheet's
        /// "temperature factor of resistivity", which is rounded to 0.01
        constexpr std::array<double, 15> RESISTANCE{1.00, 1.00, 1.00, 1.00, 1.00, 1.01, 1.02, 1.02, 1.03, 1.03, 1.04, 1.04, 1.04, 1.04, 1.05};
        constexpr double RESISTANCE_STEP = 100.0;

        [[nodiscard]] double GetResistance(double aTemp)
        {
            const double place = std::clamp(aTemp / RESISTANCE_STEP, 0.0, static_cast<double>(RESISTANCE.size() - 1U));
            const auto below = static_cast<std::size_t>(place);
            const std::size_t above = std::min(below + 1U, RESISTANCE.size() - 1U);
            return RESISTANCE[below] + (RESISTANCE[above] - RESISTANCE[below]) * (place - static_cast<double>(below));
        }
    }

    FurnaceModel::FurnaceModel()
    {
        std::transform(CONDITIONS.begin(), CONDITIONS.end(), myConditions.begin(), [](const ConditionLimits& aLimits) { return aLimits.normal; });
        myKilnTemp = GetCondition(Condition::RoomTemp);
        myProbeTemp = myKilnTemp;
    }

    void FurnaceModel::Switch(Millis anElapsed, const Coils& someCoils)
    {
        myTime += anElapsed;
        if (myWatchdogTimeout)
        {
            myWatchdogTime += anElapsed;
            myIsWatchdogTripped = myIsWatchdogTripped || myWatchdogTime >= *myWatchdogTimeout;
        }

        const bool isChattering = Has(Fault::LidSwitchChattering) && (myTime / LID_CHATTER) % 2 != 0;
        const bool isLidSwitchClosed = !myIsLidOpen && !isChattering;
        myIsLidFeedbackClosed = isLidSwitchClosed && !Has(Fault::LidSwitchDisconnected);

        const bool isK1Coil = someCoils.k1 && isLidSwitchClosed && !Has(Fault::LidContactsDisagree);
        myK1Time = isK1Coil == myK1Coil ? myK1Time + anElapsed : Millis{0};
        myK1Coil = isK1Coil;
        if (myK1Time >= GetDelay(Condition::K1Delay))
        {
            myIsK1Closed = myK1Coil;
        }
        myIsK1Closed = (myIsK1Closed && !Has(Fault::K1StuckOpen)) || Has(Fault::K1StuckClosed);

        // Any break in the coil circuit drops K2 until ON is pressed again
        myK2Hold = someCoils.k2Hold;
        myK2Latched = (myK2Latched || myOnPress > Millis{0}) && PrivIsK2CircuitClosed();
        myOnPress = std::max(myOnPress - anElapsed, Millis{0});
        myK2Time = myK2Latched == myK2Coil ? myK2Time + anElapsed : Millis{0};
        myK2Coil = myK2Latched;
        if (myK2Time >= GetDelay(Condition::K2Delay))
        {
            myIsK2Closed = myK2Coil;
        }
        myIsK2Closed = (myIsK2Closed && !Has(Fault::K2StuckOpen)) || Has(Fault::K2StuckClosed);
    }

    void FurnaceModel::Heat(Millis anElapsed, double aShare)
    {
        const double room = GetCondition(Condition::RoomTemp);
        const double seconds = std::chrono::duration<double>(anElapsed).count();
        const double thermalSeconds = seconds * GetCondition(Condition::Speed);

        // Power is the voltage times the current, compared with new elements at the normal voltage
        const double voltage = GetCondition(Condition::LineVoltage) / 100.0;
        const double factor = GetResistance(myKilnTemp);
        const double resistance = (factor > 1.0) ? factor : 1.0; // Compared with cold, so never less
        const double current = voltage * (1.0 - GetCondition(Condition::ElementWear) / 100.0) / resistance;
        const double heating = HEATER_RATE * GetCondition(Condition::HeaterPower) / 100.0 * voltage * current * aShare;
        const double loss = COOLING_RATE * (myIsLidOpen ? OPEN_LID_COOLING : 1.0) * (myKilnTemp - room);
        const double share = GetCondition(Condition::HeatCapacity) / 100.0;
        const double capacity = (share > 0.01) ? share : 0.01;
        myKilnTemp = myHeldKilnTemp.value_or(myKilnTemp + (heating - loss) * thermalSeconds / capacity);

        // One that's out of place settles near the room's temperature
        const double seen = Has(Fault::KilnProbeOutOfPlace) ? room : myKilnTemp;
        const bool isFollowing = seen == myKilnTemp && std::fabs(seen - myProbeTemp) < 5.0;
        myProbeTemp += (seen - myProbeTemp) * (isFollowing ? 1.0 : std::min(1.0, seconds / PROBE_TIME));
    }

    void FurnaceModel::PulseWatchdog()
    {
        myWatchdogTime = Millis{0};
    }

    void FurnaceModel::SetWatchdogTimeout(std::optional<Millis> aTimeout)
    {
        myWatchdogTimeout = aTimeout;
        myWatchdogTime = Millis{0};
    }

    void FurnaceModel::PressOn()
    {
        myOnPress = PRESS_TIME;
    }

    void FurnaceModel::PressOff()
    {
        myK2Latched = false;
        myOnPress = Millis{0};
    }

    void FurnaceModel::Reset()
    {
        myK2Latched = false;
        myOnPress = Millis{0};
        myIsWatchdogTripped = false;
        myWatchdogTime = Millis{0};
    }

    void FurnaceModel::SetFault(Fault aFault, bool anIsActive)
    {
        const auto bit = static_cast<std::uint32_t>(aFault);
        myFaults = anIsActive ? (myFaults | bit) : (myFaults & ~bit);
    }

    bool FurnaceModel::Has(Fault aFault) const
    {
        return (myFaults & static_cast<std::uint32_t>(aFault)) != 0U;
    }

    void FurnaceModel::SetCondition(Condition aCondition, double aValue)
    {
        const auto index = static_cast<std::size_t>(aCondition);
        if (index < myConditions.size() && std::isfinite(aValue))
        {
            myConditions[index] = std::clamp(aValue, CONDITIONS[index].lowest, CONDITIONS[index].highest);
        }
    }

    double FurnaceModel::GetCondition(Condition aCondition) const
    {
        return myConditions.at(static_cast<std::size_t>(aCondition));
    }

    Millis FurnaceModel::GetDelay(Condition aCondition) const
    {
        return Millis{std::lround(GetCondition(aCondition))};
    }

    void FurnaceModel::SetKilnTemp(double aTemp)
    {
        myHeldKilnTemp.reset();
        myKilnTemp = aTemp;
        myProbeTemp = Has(Fault::KilnProbeOutOfPlace) ? myProbeTemp : aTemp;
    }

    void FurnaceModel::HoldKilnTemp(std::optional<double> aTemp)
    {
        if (aTemp)
        {
            SetKilnTemp(*aTemp);
        }
        myHeldKilnTemp = aTemp;
    }

    void FurnaceModel::HoldCaseTemp(std::optional<double> aTemp)
    {
        myHeldCaseTemp = aTemp;
    }

    double FurnaceModel::GetCaseTemp() const
    {
        const double room = GetCondition(Condition::RoomTemp);
        return myHeldCaseTemp.value_or(room + (myKilnTemp - room) * CASE_SHARE);
    }

    double FurnaceModel::GetBoardTemp() const
    {
        const double room = GetCondition(Condition::RoomTemp);
        return room + BOARD_WARMTH + (GetCaseTemp() - room) * BOARD_SHARE;
    }

    bool FurnaceModel::CanConduct() const
    {
        return myIsK1Closed && myIsK2Closed && !Has(Fault::ElementFailed);
    }

    double FurnaceModel::GetElementCurrent() const
    {
        const double voltage = GetCondition(Condition::LineVoltage) / 100.0;
        const double wear = 1.0 - GetCondition(Condition::ElementWear) / 100.0;
        return GetCondition(Condition::ElementAmps) * voltage * wear / GetResistance(myKilnTemp);
    }

    bool FurnaceModel::PrivIsK2CircuitClosed() const
    {
        return myK2Hold && !myIsWatchdogTripped && !myIsEstopPressed && !myIsCaseSwitchOpen;
    }
}
