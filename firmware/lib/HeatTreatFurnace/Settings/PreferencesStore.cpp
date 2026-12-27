#include "Settings/PreferencesStore.hpp"

namespace HeatTreatFurnace::Settings
{
    namespace
    {
        constexpr const char* FILE_NAME = "config.conf";
    }

    PreferencesStore::PreferencesStore(Storage::IFileStore& aStore, Log::LogService& aLogger)
        : myStore(aStore),
          myLogger(aLogger)
    {
    }

    void PreferencesStore::Load()
    {
        const Preferences defaults;
        Preferences::ErrorText error;
        myPreferences = defaults;

        if (Storage::ReadAll(myStore, Storage::Folder::State, FILE_NAME, myText))
        {
            const std::uint32_t failures = myPreferences.ReadText(etl::string_view(myText));
            if (failures > 0U)
            {
                myLogger.Log(Log::LogLevel::Warn, "Preferences", "{} preferences aren't valid, so their defaults are used", failures);
            }
            if (!myPreferences.Check(error))
            {
                myLogger.Log(Log::LogLevel::Error, "Preferences", "All preferences reset to defaults: {}", error.c_str());
                myPreferences = defaults;
            }
        }
        else
        {
            myLogger.Log(Log::LogLevel::Info, "Preferences", "No saved preferences, so the defaults are used");
        }
    }

    const Preferences& PreferencesStore::Get() const&
    {
        return myPreferences;
    }

    bool PreferencesStore::Save(const Preferences& somePreferences)
    {
        myPreferences = somePreferences;
        myPreferences.WriteText(myText);
        return myStore.Write(Storage::Folder::State, FILE_NAME, etl::string_view(myText));
    }
}
