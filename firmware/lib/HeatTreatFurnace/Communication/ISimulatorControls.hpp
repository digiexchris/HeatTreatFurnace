#ifndef HEATTREATFURNACE_COMMUNICATION_ISIMULATOR_CONTROLS_HPP
#define HEATTREATFURNACE_COMMUNICATION_ISIMULATOR_CONTROLS_HPP

#include "Communication/IStateProvider.hpp"
#include "Communication/Generated/furnace_generated.h"

namespace HeatTreatFurnace::Communication
{
    /// Commands that only make sense in the simulator. The ESP32 has no implementation, so they are refused there
    class ISimulatorControls
    {
    public:
        virtual ~ISimulatorControls() = default;
        ISimulatorControls(const ISimulatorControls&) = delete;
        ISimulatorControls& operator=(const ISimulatorControls&) = delete;
        ISimulatorControls(ISimulatorControls&&) = delete;
        ISimulatorControls& operator=(ISimulatorControls&&) = delete;

        /// Fill in what only the simulator knows
        virtual void AddState(FurnaceStateData& aState) const = 0;
        virtual void SetTimeScale(float aScale) = 0;
        /// Press ON or OFF at the furnace
        virtual void PressButton(bool anIsOn) = 0;
        virtual void SetLid(bool anIsOpen) = 0;
        /// Whether the furnace gets the time from the internet
        virtual void SetInternet(bool anIsConnected) = 0;
        virtual void SetFault(::Furnace::SimulatedFault aFault, bool anIsActive) = 0;
        virtual void SetCondition(::Furnace::SimulatedCondition aCondition, float aValue) = 0;

    protected:
        ISimulatorControls() = default;
    };
}

#endif // HEATTREATFURNACE_COMMUNICATION_ISIMULATOR_CONTROLS_HPP
