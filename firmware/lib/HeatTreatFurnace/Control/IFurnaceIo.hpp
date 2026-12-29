#ifndef HEATTREATFURNACE_CONTROL_I_FURNACE_IO_HPP
#define HEATTREATFURNACE_CONTROL_I_FURNACE_IO_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    /// The furnace's sensors and outputs. Implemented by the ESP32 drivers, the simulator, and tests
    class IFurnaceIo
    {
    public:
        virtual ~IFurnaceIo() = default;
        IFurnaceIo(const IFurnaceIo&) = delete;
        IFurnaceIo& operator=(const IFurnaceIo&) = delete;
        IFurnaceIo(IFurnaceIo&&) = delete;
        IFurnaceIo& operator=(IFurnaceIo&&) = delete;

        /// Set up the thermocouples. Called at startup, and when the preferences change, which is never while heating
        virtual void Configure(const ControlConfig& aConfig) = 0;
        virtual Readings Read() = 0;
        /**
         * @brief Pass the command to the SSR's timer. See SsrTimer
         *
         * SsrMode::Off must also switch the pin off directly, without waiting for the timer.
         */
        virtual void SetSsr(const SsrCommand& aCommand) = 0;
        virtual void SetK1(bool anIsClosed) = 0;
        /// False trips K2 and keeps it tripped. How that maps to the trip relay's pin is up to the driver
        virtual void SetK2Hold(bool anIsHeld) = 0;
        virtual void PulseWatchdog() = 0;

    protected:
        IFurnaceIo() = default;
    };
}

#endif // HEATTREATFURNACE_CONTROL_I_FURNACE_IO_HPP
