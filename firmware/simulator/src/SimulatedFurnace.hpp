#pragma once

#include "Communication/Generated/furnace_generated.h"
#include "Control/IFurnaceIo.hpp"
#include "SimulatorConfig.hpp"

namespace Simulator
{
    using HeatTreatFurnace::Control::Millis;

    /**
     * @brief Simulated kiln, contactors, SSR and sensors
     *
     * Knows nothing about modes or targets: like the real furnace, it heats when both contactors are closed
     * and the SSR is on.
     */
    class SimulatedFurnace : public HeatTreatFurnace::Control::IFurnaceIo
    {
    public:
        SimulatedFurnace();

        HeatTreatFurnace::Control::Readings Read() override;
        void SetSsr(bool anIsOn) override;
        void SetK1(bool anIsClosed) override;
        void SetK2Hold(bool anIsHeld) override;
        void PulseWatchdog() override;

        /// Press ON or OFF at the furnace. ON does nothing while a fault holds K2 open
        void PressButton(bool anIsOn);

        void SetFault(::Furnace::SimulatedFault aFault, bool anIsActive);
        /// One bit for each SimulatedFault that's on
        [[nodiscard]] uint32_t GetFaults() const { return myFaults; }

        void Advance(Millis anElapsed);

        /// Average over the last simulated minute, in °C per hour
        [[nodiscard]] float GetTempChange() const { return myTempChange; }

    private:
        [[nodiscard]] bool PrivIsPowered() const;
        [[nodiscard]] bool PrivHas(::Furnace::SimulatedFault aFault) const;

        HeatTreatFurnace::Control::Readings myReadings;
        float myKilnTemp = Config::AMBIENT_TEMP; ///< What the kiln really is, whatever the sensor says
        uint32_t myFaults = 0U;
        Millis myK1Time{0};
        Millis myRateTime{0};
        float myRateStartTemp = Config::AMBIENT_TEMP;
        float myTempChange = 0.0f;
        bool mySsr = false;
        bool myK1 = false;
        bool myK2Hold = false;
        bool myK2 = false;
    };
}
