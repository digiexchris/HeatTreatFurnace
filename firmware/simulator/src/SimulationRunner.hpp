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
        SimulationRunner();

        /**
         * @brief Create the control loop
         * @param aMailbox Shared with the rest of the firmware
         * @param someSettings From the preferences
         */
        void Start(HeatTreatFurnace::Control::Mailbox& aMailbox, const HeatTreatFurnace::Control::ControlSettings& someSettings);
        /// The furnace while the ESP32 isn't running: every output is released, and the kiln cools
        void RunWithoutFirmware(HeatTreatFurnace::Control::Millis aTime);
        /// Only valid after Start
        [[nodiscard]] HeatTreatFurnace::Control::ControlLoop& GetLoop() { return *myLoop; }

        /// Call every TICK_INTERVAL_MS
        void Tick();

        void SetTimeScale(float aScale) override;
        void PressButton(bool anIsOn) override;
        void SetLid(bool anIsOpen) override;
        void SetInternet(bool anIsConnected) override;
        void SetFault(::Furnace::SimulatedFault aFault, bool anIsActive) override;
        void SetCondition(::Furnace::SimulatedCondition aCondition, float aValue) override;
        void AddState(HeatTreatFurnace::Communication::FurnaceStateData& aState) const override;

        /// Since the firmware started
        [[nodiscard]] Millis GetUptime() const { return myUptime; }
        /// The time on the internet, in milliseconds since 1970, or no value without a connection. Faster at a faster time scale
        [[nodiscard]] std::optional<int64_t> GetInternetTimeMs() const;

    private:
        SimulatedFurnace myFurnace;
        std::optional<HeatTreatFurnace::Control::ControlLoop> myLoop;
        Millis myUptime{0};
        int64_t myTimeMs; ///< The real time, when the simulator started
        bool myHasInternet = false;
        float myTimeScale = Config::DEFAULT_TIME_SCALE;
        float myDueCycles = 0.0f;
    };
}
