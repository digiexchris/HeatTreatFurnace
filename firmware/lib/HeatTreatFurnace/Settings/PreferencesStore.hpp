#ifndef HEATTREATFURNACE_SETTINGS_PREFERENCES_STORE_HPP
#define HEATTREATFURNACE_SETTINGS_PREFERENCES_STORE_HPP

#include "Log/LogService.hpp"
#include "Settings/Preferences.hpp"
#include "Storage/IFileStore.hpp"

namespace HeatTreatFurnace::Settings
{
    /// Keeps the preferences in a file, in the same format as frontend/config.conf
    class PreferencesStore
    {
    public:
        PreferencesStore(Storage::IFileStore& aStore, Log::LogService& aLogger);

        /// Call once at startup. Anything missing or invalid gets its default
        void Load();
        [[nodiscard]] const Preferences& Get() const&;
        void Get() const&& = delete;
        /// Use these from now on, and save them. Returns false if they couldn't be saved
        [[nodiscard]] bool Save(const Preferences& somePreferences);

    private:
        Storage::IFileStore& myStore;
        Log::LogService& myLogger;
        Preferences myPreferences;
        etl::string<6144> myText;
    };
}

#endif // HEATTREATFURNACE_SETTINGS_PREFERENCES_STORE_HPP
