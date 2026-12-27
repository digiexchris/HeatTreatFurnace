#ifndef HEATTREATFURNACE_COMMUNICATION_IPROFILE_LOADER_HPP
#define HEATTREATFURNACE_COMMUNICATION_IPROFILE_LOADER_HPP

#include "Furnace/Profile/Profile.hpp"
#include <etl/string.h>
#include <etl/string_view.h>
#include <etl/vector.h>
#include <cstdint>

namespace HeatTreatFurnace::Communication
{
    inline constexpr size_t MAX_PROGRAMS = 32U;
    inline constexpr size_t MAX_PROGRAM_SIZE = 10240U;
    /// Descriptions are cut to this length in the list, so a full list fits in one message
    inline constexpr size_t MAX_LISTED_DESCRIPTION = 200U;

    struct ProgramInfo
    {
        etl::string<HeatTreatFurnace::Furnace::MAX_PROFILE_NAME_LEN> name; ///< File name
        etl::string<MAX_LISTED_DESCRIPTION> description;
        uint32_t size = 0U;
    };

    using ProgramList = etl::vector<ProgramInfo, MAX_PROGRAMS>;
    using ProgramContent = etl::string<MAX_PROGRAM_SIZE>;

    /**
     * @brief Abstract interface for reading stored programs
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

        /// List the stored programs, sorted by name
        virtual void ListPrograms(ProgramList& aOutPrograms) = 0;

        /// Read a program file as text. Returns false if it doesn't exist or is too large
        virtual bool ReadProgram(etl::string_view aName, ProgramContent& aOutContent) = 0;

    protected:
        IProfileLoader() = default;
    };
} // namespace HeatTreatFurnace::Communication

#endif // HEATTREATFURNACE_COMMUNICATION_IPROFILE_LOADER_HPP
