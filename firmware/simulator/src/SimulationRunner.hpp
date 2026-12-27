#pragma once

#include "Communication/ISimulatorControls.hpp"
#include "Control/ControlLoop.hpp"
#include "SimulatedFurnace.hpp"

#include <cstdint>
#include <optional>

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
        /**
         * @brief Create the control loop
         * @param aMailbox Shared with the rest of the firmware
         * @param someSettings From the preferences
         * @param aStartTimeMs Simulated clock time to start from, in milliseconds since 1970. The clock never goes back
         */
        void Start(HeatTreatFurnace::Control::Mailbox& aMailbox, const HeatTreatFurnace::Control::ControlSettings& someSettings, int64_t aStartTimeMs);
        /// The furnace while the ESP32 isn't running: every output is released, and the kiln cools
        void RunWithoutFirmware(HeatTreatFurnace::Control::Millis aTime);
        /// Only valid after Start
        [[nodiscard]] HeatTreatFurnace::Control::ControlLoop& GetLoop() { return *myLoop; }

        /// Call every TICK_INTERVAL_MS
        void Tick();

        void SetTimeScale(float aScale) override;
        void PressButton(bool anIsOn) override;
        void SetLid(bool anIsOpen) override;
        void SetFault(::Furnace::SimulatedFault aFault, bool anIsActive) override;
        void AddState(HeatTreatFurnace::Communication::FurnaceStateData& aState) const override;

        [[nodiscard]] int64_t GetTimeMs() const { return myTimeMs; }

    private:
        SimulatedFurnace myFurnace;
        std::optional<HeatTreatFurnace::Control::ControlLoop> myLoop;
        int64_t myTimeMs = 0;
        float myTimeScale = Config::DEFAULT_TIME_SCALE;
        float myDueCycles = 0.0f;
    };
}
