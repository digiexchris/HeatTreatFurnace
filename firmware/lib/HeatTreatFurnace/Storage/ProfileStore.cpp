#include "Storage/ProfileStore.hpp"

#include "Text/Counting.hpp"
#include "Text/JsonReader.hpp"

#include <etl/algorithm.h>

namespace HeatTreatFurnace::Storage
{
    namespace
    {
        constexpr const char* EXTENSION = ".json";
        constexpr std::size_t EXTENSION_SIZE = 5U;
        constexpr const char* BAD_NAME = "Use up to 59 letters, digits, spaces, and . _ - in the name";
    }

    ProfileStore::ProfileStore(IFileStore& aStore, LastRunStore& someLastRuns)
        : myStore(aStore),
          myLastRuns(someLastRuns)
    {
    }

    void ProfileStore::List(ProfileList& aProfiles)
    {
        aProfiles.clear();
        myStore.List(Folder::Profiles, myFiles);

        for (const FileInfo& file : myFiles)
        {
            ProfileInfo profile;
            const bool isJson = etl::string_view(file.name).ends_with(EXTENSION);
            const bool isNameValid = PrivMakeName(etl::string_view(file.name), profile.name);
            if (isJson && isNameValid && (!aProfiles.full()))
            {
                profile.size = file.size;
                profile.lastRun = myLastRuns.Find(etl::string_view(profile.name));
                if (ReadAll(myStore, Folder::Profiles, etl::string_view(file.name), myContent))
                {
                    Text::JsonReader reader{etl::string_view(myContent)};
                    etl::string<16> key;
                    PrivDescribe(profile);
                    bool isReading = reader.BeginObject();
                    while (isReading)
                    {
                        isReading = reader.NextKey(key);
                        const Text::JsonReader::Type type = reader.GetType();
                        if (isReading)
                        {
                            const bool isDescription = (key == "description") && (type == Text::JsonReader::Type::String);
                            isReading = isDescription ? reader.ReadString(profile.description) : reader.Skip();
                        }
                    }
                }
                aProfiles.push_back(profile);
            }
        }
    }

    void ProfileStore::ListNames(ProfileNames& someNames)
    {
        someNames.clear();
        myStore.List(Folder::Profiles, myFiles);
        for (const FileInfo& file : myFiles)
        {
            Name name;
            const bool isJson = etl::string_view(file.name).ends_with(EXTENSION);
            const bool isNameValid = PrivMakeName(etl::string_view(file.name), name);
            if (isJson && isNameValid && (!someNames.full()))
            {
                someNames.push_back(name);
            }
        }
    }

    bool ProfileStore::Read(const etl::string_view& aName, ProfileContent& aContent)
    {
        Name name;
        bool isRead = false;
        if (PrivMakeName(aName, name))
        {
            isRead = ReadAll(myStore, Folder::Profiles, etl::string_view(name), aContent);
        }
        return isRead;
    }

    bool ProfileStore::Load(const etl::string_view& aName, Furnace::Profile& aProfile, ErrorText& anError)
    {
        Name name;
        bool isLoaded = false;

        if (!Read(aName, myContent))
        {
            anError = "Profile not found, or too large";
        }
        else if (PrivMakeName(aName, name))
        {
            isLoaded = ParseProfile(etl::string_view(myContent), aProfile, anError);
            aProfile.name = name;
        }
        else
        {
            anError = BAD_NAME;
        }

        return isLoaded;
    }

    bool ProfileStore::Save(const etl::string_view& aName, const etl::string_view& aContent, ErrorText& anError)
    {
        Name name;
        bool isSaved = false;

        if (!PrivMakeName(aName, name))
        {
            anError = BAD_NAME;
        }
        else if (aContent.size() > MAX_PROFILE_SIZE)
        {
            anError = "This profile is larger than 10 KB";
        }
        else if (!ParseProfile(aContent, myProfile, anError))
        {
            // The error says why
        }
        else if (!PrivCanAdd(name))
        {
            anError = "There is only room for 32 profiles. Delete one first";
        }
        else
        {
            isSaved = myStore.Write(Folder::Profiles, etl::string_view(name), aContent);
            anError = isSaved ? "" : "The profile couldn't be written. The storage may be full";
            if (isSaved)
            {
                myLastRuns.MarkEdited(etl::string_view(name));
            }
        }

        return isSaved;
    }

    bool ProfileStore::Remove(const etl::string_view& aName, ErrorText& anError)
    {
        Name name;
        bool isRemoved = false;
        if (PrivMakeName(aName, name))
        {
            isRemoved = myStore.Remove(Folder::Profiles, etl::string_view(name));
            if (isRemoved)
            {
                myLastRuns.Remove(etl::string_view(name));
            }
        }
        anError = isRemoved ? "" : "Profile not found, or it can't be deleted";
        return isRemoved;
    }

    bool ProfileStore::PrivMakeName(const etl::string_view& aName, Name& aFileName)
    {
        constexpr const char* ALLOWED = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._- ";
        etl::string_view base = aName;
        if (base.ends_with(EXTENSION))
        {
            base.remove_suffix(EXTENSION_SIZE);
        }

        const bool isHidden = base.starts_with('.');
        const bool hasSpaceFirst = base.starts_with(' ');
        const bool hasOther = base.find_first_not_of(ALLOWED) < base.size();
        const bool isValid = (!base.empty()) && (base.size() <= Text::Subtract(aFileName.max_size(), EXTENSION_SIZE)) &&
                             (!isHidden) && (!hasSpaceFirst) && (!hasOther);
        if (isValid)
        {
            aFileName.assign(base.begin(), base.end());
            (void)aFileName.append(EXTENSION);
        }

        return isValid;
    }

    void ProfileStore::PrivDescribe(ProfileInfo& anInfo)
    {
        ErrorText error;
        if (ParseProfile(etl::string_view(myContent), myProfile, error))
        {
            anInfo.highestTemp = myProfile.startTemp;
            for (const Furnace::ProfileSegment& segment : myProfile.segments)
            {
                anInfo.length += segment.rampTime + segment.dwellTime;
                anInfo.highestTemp = etl::max(anInfo.highestTemp, segment.target);
            }
        }
    }

    bool ProfileStore::PrivCanAdd(const Name& aName)
    {
        const bool exists = myStore.GetSize(Folder::Profiles, etl::string_view(aName)).has_value();
        myStore.List(Folder::Profiles, myFiles);
        return exists || (myFiles.size() < MAX_PROFILES);
    }
}
