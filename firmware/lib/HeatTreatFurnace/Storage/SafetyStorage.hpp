#ifndef HEATTREATFURNACE_STORAGE_SAFETY_STORAGE_HPP
#define HEATTREATFURNACE_STORAGE_SAFETY_STORAGE_HPP

#include "Storage/IFileStore.hpp"
#include "Storage/ISafetyStorage.hpp"

namespace HeatTreatFurnace::Storage
{
    /// Keeps the fault and calibration in a file with a checksum
    class SafetyStorage : public ISafetyStorage
    {
    public:
        explicit SafetyStorage(IFileStore& aStore);

        LoadResult Load(Control::SavedSafety& aSaved) override;
        bool Save(const Control::SavedSafety& aSaved) override;

    private:
        IFileStore& myStore;
        etl::string<1024> myText;
    };
}

#endif // HEATTREATFURNACE_STORAGE_SAFETY_STORAGE_HPP
