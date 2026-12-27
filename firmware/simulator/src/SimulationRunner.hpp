#pragma once

#include "Communication/ISimulatorControls.hpp"
#include "Control/ControlLoop.hpp"
#include "SimulatedFurnace.hpp"

#include <cstdint>

namespace Simulator
{
    /**
     * @brief Runs the firmware's control loop against the simulated furnace
     *
     * A faster time scale runs more control cycles per tick, not longer ones, so the control loop behaves the same
     * at every speed.
     */
    class SimulationRunner : public HeatTreatFurnace::Communication::ISimulatorControls
    {
    public:
        /// @param aStartTimeMs Simulated clock time to start from, in milliseconds since 1970
        SimulationRunner(HeatTreatFurnace::Control::Mailbox& aMailbox, int64_t aStartTimeMs);

        /// Call every TICK_INTERVAL_MS
        void Tick();

        void SetTimeScale(float aScale) override;
        void PressButton(bool anIsOn) override;
        void SetFault(::Furnace::SimulatedFault aFault, bool anIsActive) override;
        /// Bring back a saved fault and calibration. Call before the first tick
        void Restore(const HeatTreatFurnace::Control::SavedSafety& aSaved);

        [[nodiscard]] float GetTimeScale() const { return myTimeScale; }
        [[nodiscard]] float GetTempChange() const { return myFurnace.GetTempChange(); }
        [[nodiscard]] uint32_t GetFaults() const { return myFurnace.GetFaults(); }
        [[nodiscard]] int64_t GetTimeMs() const { return myTimeMs; }

    private:
        SimulatedFurnace myFurnace;
        HeatTreatFurnace::Control::ControlLoop myLoop;
        int64_t myTimeMs;
        float myTimeScale = Config::DEFAULT_TIME_SCALE;
        float myDueCycles = 0.0f;
    };
}
