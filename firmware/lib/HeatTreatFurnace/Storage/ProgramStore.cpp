#include "Storage/ProgramStore.hpp"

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

    ProgramStore::ProgramStore(IFileStore& aStore)
        : myStore(aStore)
    {
    }

    void ProgramStore::List(ProgramList& aPrograms)
    {
        aPrograms.clear();
        myStore.List(Folder::Programs, myFiles);

        for (const FileInfo& file : myFiles)
        {
            ProgramInfo program;
            const bool isJson = etl::string_view(file.name).ends_with(EXTENSION);
            const bool isNameValid = PrivMakeName(etl::string_view(file.name), program.name);
            if (isJson && isNameValid && (!aPrograms.full()))
            {
                program.size = file.size;
                if (ReadAll(myStore, Folder::Programs, etl::string_view(file.name), myContent))
                {
                    Text::JsonReader reader{etl::string_view(myContent)};
                    etl::string<16> key;
                    bool isReading = reader.BeginObject();
                    while (isReading)
                    {
                        isReading = reader.NextKey(key);
                        const Text::JsonReader::Type type = reader.GetType();
                        if (isReading)
                        {
                            const bool isDescription = (key == "description") && (type == Text::JsonReader::Type::String);
                            isReading = isDescription ? reader.ReadString(program.description) : reader.Skip();
                        }
                    }
                }
                aPrograms.push_back(program);
            }
        }
    }

    bool ProgramStore::Read(const etl::string_view& aName, ProgramContent& aContent)
    {
        Name name;
        bool isRead = false;
        if (PrivMakeName(aName, name))
        {
            isRead = ReadAll(myStore, Folder::Programs, etl::string_view(name), aContent);
        }
        return isRead;
    }

    bool ProgramStore::Load(const etl::string_view& aName, Furnace::Profile& aProfile, ErrorText& anError)
    {
        Name name;
        bool isLoaded = false;

        if (!Read(aName, myContent))
        {
            anError = "Program not found, or too large";
        }
        else if (PrivMakeName(aName, name))
        {
            isLoaded = ParseProgram(etl::string_view(myContent), aProfile, anError);
            aProfile.name = name;
        }
        else
        {
            anError = BAD_NAME;
        }

        return isLoaded;
    }

    bool ProgramStore::Save(const etl::string_view& aName, const etl::string_view& aContent, ErrorText& anError)
    {
        Name name;
        bool isSaved = false;

        if (!PrivMakeName(aName, name))
        {
            anError = BAD_NAME;
        }
        else if (aContent.size() > MAX_PROGRAM_SIZE)
        {
            anError = "The program is larger than 10 KB";
        }
        else if (!ParseProgram(aContent, myProfile, anError))
        {
            // The error says why
        }
        else if (!PrivCanAdd(name))
        {
            anError = "There is only room for 32 programs. Delete one first";
        }
        else
        {
            isSaved = myStore.Write(Folder::Programs, etl::string_view(name), aContent);
            anError = isSaved ? "" : "The program couldn't be written. The storage may be full";
        }

        return isSaved;
    }

    bool ProgramStore::Remove(const etl::string_view& aName, ErrorText& anError)
    {
        Name name;
        bool isRemoved = false;
        if (PrivMakeName(aName, name))
        {
            isRemoved = myStore.Remove(Folder::Programs, etl::string_view(name));
        }
        anError = isRemoved ? "" : "Program not found, or it can't be deleted";
        return isRemoved;
    }

    bool ProgramStore::PrivMakeName(const etl::string_view& aName, Name& aFileName)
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

    bool ProgramStore::PrivCanAdd(const Name& aName)
    {
        const bool exists = myStore.GetSize(Folder::Programs, etl::string_view(aName)).has_value();
        myStore.List(Folder::Programs, myFiles);
        return exists || (myFiles.size() < MAX_PROGRAMS);
    }
}
