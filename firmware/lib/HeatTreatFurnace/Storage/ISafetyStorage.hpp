#ifndef HEATTREATFURNACE_STORAGE_ISAFETY_STORAGE_HPP
#define HEATTREATFURNACE_STORAGE_ISAFETY_STORAGE_HPP

#include "Control/ControlTypes.hpp"

#include <cstdint>

namespace HeatTreatFurnace::Storage
{
    enum class LoadResult : std::uint8_t
    {
        Nothing, ///< Nothing has been saved yet
        Loaded,
        Damaged ///< Something was saved, but it can't be read
    };

    /// Keeps the fault and calibration through a reboot. Implemented for flash on the ESP32, and a file in the simulator
    class ISafetyStorage
    {
    public:
        virtual ~ISafetyStorage() = default;
        ISafetyStorage(const ISafetyStorage&) = delete;
        ISafetyStorage& operator=(const ISafetyStorage&) = delete;
        ISafetyStorage(ISafetyStorage&&) = delete;
        ISafetyStorage& operator=(ISafetyStorage&&) = delete;

        virtual LoadResult Load(Control::SavedSafety& aSaved) = 0;
        /// Must leave either the old or the new data if the power fails part way through
        virtual bool Save(const Control::SavedSafety& aSaved) = 0;

    protected:
        ISafetyStorage() = default;
    };
}

#endif // HEATTREATFURNACE_STORAGE_ISAFETY_STORAGE_HPP
