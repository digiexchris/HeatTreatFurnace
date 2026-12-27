#ifndef HEATTREATFURNACE_STORAGE_PROFILE_TEXT_HPP
#define HEATTREATFURNACE_STORAGE_PROFILE_TEXT_HPP

#include "Furnace/Profile/Profile.hpp"

#include <etl/string.h>
#include <etl/string_view.h>

namespace HeatTreatFurnace::Storage
{
    inline constexpr std::size_t MAX_ERROR_LENGTH = 120U;
    using ErrorText = etl::string<MAX_ERROR_LENGTH>;

    /**
     * @brief Read a profile from JSON, as described in docs/user/profile-format.md
     *
     * Refuses names it doesn't know, so a typing mistake can't go unnoticed. The web page has the same checks, with the same
     * messages, in frontend/src/profile.ts. The files in testdata/profiles check both.
     * @param aText The JSON text
     * @param aProfile Filled in on success. The name is left alone, as it's the file name
     * @param anError On failure, what's wrong
     */
    [[nodiscard]] bool ParseProfile(const etl::string_view& aText, Furnace::Profile& aProfile, ErrorText& anError);

    /// Check the temperatures against the limits in the preferences, in °C. Returns false if the furnace can't run the profile
    [[nodiscard]] bool CheckLimits(const Furnace::Profile& aProfile, float aMinTarget, float aMaxTarget, ErrorText& anError);

    /// Add a profile as JSON, without its name and description
    void WriteProfile(const Furnace::Profile& aProfile, etl::istring& aText);
}

#endif // HEATTREATFURNACE_STORAGE_PROFILE_TEXT_HPP
