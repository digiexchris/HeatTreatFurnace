#pragma once

#include "Communication/IProfileLoader.hpp"
#include "SimulatorConfig.hpp"
#include <etl/string.h>

namespace Simulator
{
    /**
     * @brief Profile loader that reads JSON program files
     *
     * Loads program definitions from JSON files in the programs directory.
     * JSON format:
     * {
     *   "description": "A test heat treatment program",
     *   "segments": [
     *     {
     *       "target": 100,
     *       "ramp_time": { "hours": 0, "minutes": 10, "seconds": 0 },
     *       "dwell_time": { "hours": 0, "minutes": 5, "seconds": 0 }
     *     }
     *   ]
     * }
     */
    class SimulatorProfileLoader : public HeatTreatFurnace::Communication::IProfileLoader
    {
    public:
        /**
         * @brief Construct with path to programs directory
         * @param aProgramsDir Path to directory containing program JSON files
         */
        explicit SimulatorProfileLoader(const char* aProgramsDir);

        ~SimulatorProfileLoader() override = default;

        bool LoadProfile(etl::string_view aName,
                         HeatTreatFurnace::Furnace::Profile& aOutProfile) override;

        void ListPrograms(HeatTreatFurnace::Communication::ProgramList& aOutPrograms) override;

        bool ReadProgram(etl::string_view aName,
                         HeatTreatFurnace::Communication::ProgramContent& aOutContent) override;

    private:
        /// Full path for a program name, with or without ".json". Empty if the name isn't allowed
        [[nodiscard]] etl::string<Config::MAX_PATH_LENGTH> PrivGetPath(etl::string_view aName) const;

        etl::string<Config::MAX_PATH_LENGTH> myProgramsDir;
    };
} // namespace Simulator
