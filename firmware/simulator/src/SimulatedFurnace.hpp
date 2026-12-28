#pragma once

#include "Communication/Generated/furnace_generated.h"
#include "Control/IFurnaceIo.hpp"
#include "Control/SsrTimer.hpp"
#include "SimulatorConfig.hpp"

#include <array>
#include <deque>
#include <utility>

namespace Simulator
{
    using HeatTreatFurnace::Control::Micros;
    using HeatTreatFurnace::Control::Millis;

    /**
     * @brief Simulated kiln, contactors, SSR and sensors
     *
     * Knows nothing about modes or targets: like the real furnace, it heats when both contactors are closed
     * and the SSR is on. The SSR only switches when the mains voltage crosses zero, twice in each cycle.
     */
    class SimulatedFurnace : public HeatTreatFurnace::Control::IFurnaceIo
    {
    public:
        SimulatedFurnace();

        HeatTreatFurnace::Control::Readings Read() override;
        void SetSsr(const HeatTreatFurnace::Control::SsrCommand& aCommand) override;
        void SetK1(bool anIsClosed) override;
        void SetK2Hold(bool anIsHeld) override;
        void PulseWatchdog() override;

        /// Press ON or OFF at the furnace. ON does nothing while a fault holds K2 open
        void PressButton(bool anIsOn);

        /// The lid switch also has a contact in series with K1's coil
        void SetLid(bool anIsOpen);

        void SetCondition(::Furnace::SimulatedCondition aCondition, float aValue);
        [[nodiscard]] float GetCondition(::Furnace::SimulatedCondition aCondition) const { return myConditions.at(static_cast<size_t>(aCondition)); }
        /// What the furnace really is, whatever the sensor says
        [[nodiscard]] float GetKilnTemp() const { return myKilnTemp; }

        void SetFault(::Furnace::SimulatedFault aFault, bool anIsActive);
        /// One bit for each SimulatedFault that's on
        [[nodiscard]] uint32_t GetFaults() const { return myFaults; }

        void Advance(Millis anElapsed);

    private:
        [[nodiscard]] bool PrivIsPowered() const;
        void PrivRunTimer();
        /// The SSR follows its input after a delay
        void PrivMoveSsr();
        void PrivSwitchK2(bool anIsOn);
        void PrivMoveContactors(Millis anElapsed);
        [[nodiscard]] Millis PrivGetDelay(::Furnace::SimulatedCondition aCondition) const;
        [[nodiscard]] float PrivGetElementCurrent() const; ///< While on
        /// The mains voltage crosses zero: record the half cycle that ends, and start the next
        void PrivCrossZero();
        [[nodiscard]] float PrivGetCurrent() const; ///< Over the last 2 mains cycles
        [[nodiscard]] bool PrivHas(::Furnace::SimulatedFault aFault) const;

        HeatTreatFurnace::Control::Readings myReadings;
        std::array<float, Config::CONDITIONS.size()> myConditions{};
        float myKilnTemp;
        uint32_t myFaults = 0U;
        Millis myK1Time{0}; ///< Since each coil was switched
        Millis myK2Time{0};
        std::deque<std::pair<std::chrono::nanoseconds, bool>> mySsrChanges; ///< Those its output hasn't followed yet
        HeatTreatFurnace::Control::SsrTimer mySsrTimer;
        HeatTreatFurnace::Control::SsrStatus myMeasured;
        std::array<bool, 4> myHalfCycles{}; ///< Whether current flowed in each of the latest ones
        size_t myHalfCycle = 0;
        std::chrono::nanoseconds myNow{0};
        std::chrono::nanoseconds myNextCrossing{0};
        std::chrono::nanoseconds myNextTimer{0};
        std::chrono::nanoseconds myPoweredTime{0}; ///< Since the last Advance
        float myPeakCurrent = 0.0f;
        bool mySsrInput = false;
        bool mySsr = false;
        bool myIsLidOpen = false;
        bool myK1Coil = false; ///< Commanded on, with the lid switch's contact closed
        bool myIsConducting = false; ///< Until the next crossing
        bool myK1 = false;
        bool myK2Hold = false;
        bool myK2Coil = false;
    };
}
