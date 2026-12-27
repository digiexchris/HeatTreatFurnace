#ifndef HEATTREATFURNACE_STORAGE_PROGRAM_STORE_HPP
#define HEATTREATFURNACE_STORAGE_PROGRAM_STORE_HPP

#include "Storage/IFileStore.hpp"
#include "Storage/ProgramText.hpp"

namespace HeatTreatFurnace::Storage
{
    inline constexpr std::size_t MAX_PROGRAMS = 32U;
    inline constexpr std::size_t MAX_PROGRAM_SIZE = 10240U;
    /// Descriptions are cut to this length in the list, so a full list fits in one message
    inline constexpr std::size_t MAX_LISTED_DESCRIPTION = 200U;

    struct ProgramInfo
    {
        etl::string<Furnace::MAX_PROFILE_NAME_LEN> name; ///< File name
        etl::string<MAX_LISTED_DESCRIPTION> description;
        std::uint32_t size = 0U;
    };

    using ProgramList = etl::vector<ProgramInfo, MAX_PROGRAMS>;
    using ProgramContent = etl::string<MAX_PROGRAM_SIZE>;

    /// The programs, kept as JSON files. Names may be given with or without ".json"
    class ProgramStore
    {
    public:
        explicit ProgramStore(IFileStore& aStore);

        /// Sorted by name
        void List(ProgramList& aPrograms);
        [[nodiscard]] bool Read(const etl::string_view& aName, ProgramContent& aContent);

        /// Each of these explains a failure in the error text
        [[nodiscard]] bool Load(const etl::string_view& aName, Furnace::Profile& aProfile, ErrorText& anError);
        /// Only saves a valid program
        [[nodiscard]] bool Save(const etl::string_view& aName, const etl::string_view& aContent, ErrorText& anError);
        [[nodiscard]] bool Remove(const etl::string_view& aName, ErrorText& anError);

    private:
        using Name = etl::string<Furnace::MAX_PROFILE_NAME_LEN>;

        /// Names come from the network, so this keeps them to plain file names. Returns false if it isn't one
        [[nodiscard]] static bool PrivMakeName(const etl::string_view& aName, Name& aFileName);
        [[nodiscard]] bool PrivCanAdd(const Name& aName);

        IFileStore& myStore;
        FileList myFiles; ///< Too large for a task's stack, like the next two
        ProgramContent myContent;
        Furnace::Profile myProfile;
    };
}

#endif // HEATTREATFURNACE_STORAGE_PROGRAM_STORE_HPP
