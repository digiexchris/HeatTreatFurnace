#pragma once

#include "Storage/ISafetyStorage.hpp"

#include <string>

namespace Simulator
{
    /// Keeps the fault and calibration in a JSON file. Without a file name, nothing is kept
    class SimulatorSafetyStorage : public HeatTreatFurnace::Storage::ISafetyStorage
    {
    public:
        explicit SimulatorSafetyStorage(std::string aPath);

        HeatTreatFurnace::Storage::LoadResult Load(HeatTreatFurnace::Control::SavedSafety& aSaved) override;
        bool Save(const HeatTreatFurnace::Control::SavedSafety& aSaved) override;

    private:
        std::string myPath;
    };
}
