#ifndef HEATTREATFURNACE_STORAGE_PROFILE_STORE_HPP
#define HEATTREATFURNACE_STORAGE_PROFILE_STORE_HPP

#include "Storage/IFileStore.hpp"
#include "Storage/LastRunStore.hpp"
#include "Storage/ProfileText.hpp"

namespace HeatTreatFurnace::Storage
{
    inline constexpr std::size_t MAX_PROFILES = 32U;
    inline constexpr std::size_t MAX_PROFILE_SIZE = 10240U;
    /// Descriptions are cut to this length in the list, so a full list fits in one message
    inline constexpr std::size_t MAX_LISTED_DESCRIPTION = 200U;

    struct ProfileInfo
    {
        etl::string<Furnace::MAX_PROFILE_NAME_LEN> name; ///< File name
        etl::string<MAX_LISTED_DESCRIPTION> description;
        std::uint32_t size = 0U;
        std::chrono::seconds length{0}; ///< 0 if the file isn't a valid profile, like the next one
        float highestTemp = 0.0F;
        std::optional<LastRun> lastRun;
    };

    using ProfileList = etl::vector<ProfileInfo, MAX_PROFILES>;
    using ProfileNames = etl::vector<etl::string<Furnace::MAX_PROFILE_NAME_LEN>, MAX_PROFILES>;
    using ProfileContent = etl::string<MAX_PROFILE_SIZE>;

    /// The profiles, kept as JSON files. Names may be given with or without ".json"
    class ProfileStore
    {
    public:
        ProfileStore(IFileStore& aStore, LastRunStore& someLastRuns);

        /// Sorted by name
        void List(ProfileList& aProfiles);
        /// The same names, without reading each file
        void ListNames(ProfileNames& someNames);
        [[nodiscard]] bool Read(const etl::string_view& aName, ProfileContent& aContent);

        /// Each of these explains a failure in the error text
        [[nodiscard]] bool Load(const etl::string_view& aName, Furnace::Profile& aProfile, ErrorText& anError);
        /// Only saves a valid profile
        [[nodiscard]] bool Save(const etl::string_view& aName, const etl::string_view& aContent, ErrorText& anError);
        [[nodiscard]] bool Remove(const etl::string_view& aName, ErrorText& anError);

    private:
        using Name = etl::string<Furnace::MAX_PROFILE_NAME_LEN>;

        /// Names come from the network, so this keeps them to plain file names. Returns false if it isn't one
        [[nodiscard]] static bool PrivMakeName(const etl::string_view& aName, Name& aFileName);
        /// Fill in the length and highest temperature of the profile in myContent
        void PrivDescribe(ProfileInfo& anInfo);
        [[nodiscard]] bool PrivCanAdd(const Name& aName);

        IFileStore& myStore;
        LastRunStore& myLastRuns;
        FileList myFiles; ///< Too large for a task's stack, like the next two
        ProfileContent myContent;
        Furnace::Profile myProfile;
    };
}

#endif // HEATTREATFURNACE_STORAGE_PROFILE_STORE_HPP
