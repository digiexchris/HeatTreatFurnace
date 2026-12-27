#ifndef HEATTREATFURNACE_COMMUNICATION_IPROFILE_LOADER_HPP
#define HEATTREATFURNACE_COMMUNICATION_IPROFILE_LOADER_HPP

#include "Furnace/Profile/Profile.hpp"
#include <etl/string_view.h>

namespace HeatTreatFurnace::Communication
{
    /**
     * @brief Abstract interface for loading profiles by name
     *
     * Implementations:
     * - Real implementation loads from filesystem/storage (future)
     * - Mock implementation returns pre-configured test profiles
     */
    class IProfileLoader
    {
    public:
        virtual ~IProfileLoader() = default;
        IProfileLoader(const IProfileLoader&) = delete;
        IProfileLoader& operator=(const IProfileLoader&) = delete;
        IProfileLoader(IProfileLoader&&) = delete;
        IProfileLoader& operator=(IProfileLoader&&) = delete;

        /**
         * @brief Load a profile by name
         * @param aName Profile name to load
         * @param aOutProfile Output profile to populate
         * @return true if profile was found and loaded, false otherwise
         */
        virtual bool LoadProfile(etl::string_view aName, HeatTreatFurnace::Furnace::Profile& aOutProfile) = 0;

    protected:
        IProfileLoader() = default;
    };
} // namespace HeatTreatFurnace::Communication

#endif // HEATTREATFURNACE_COMMUNICATION_IPROFILE_LOADER_HPP
