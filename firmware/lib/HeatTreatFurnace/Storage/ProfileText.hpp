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
     * @brief Read a profile from JSON, as described in API.md
     * @param aText The JSON text
     * @param aProfile Filled in on success. The name is left alone, as it's the file name
     * @param anError On failure, what's wrong
     */
    [[nodiscard]] bool ParseProfile(const etl::string_view& aText, Furnace::Profile& aProfile, ErrorText& anError);

    /// Add a profile as JSON, without its name and description
    void WriteProfile(const Furnace::Profile& aProfile, etl::istring& aText);
}

#endif // HEATTREATFURNACE_STORAGE_PROFILE_TEXT_HPP
