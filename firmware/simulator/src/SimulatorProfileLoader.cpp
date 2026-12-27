#include "SimulatorProfileLoader.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <iterator>
#include <string>

namespace Simulator
{
    namespace
    {
        constexpr etl::string_view EXTENSION(".json");

        /// Read {"hours": 1, "minutes": 30, "seconds": 0}. Missing parts count as zero
        bool ParseTime(const nlohmann::json& aJson, std::chrono::seconds& aOutTime)
        {
            constexpr int MAX_PART = 100000;
            if (!aJson.is_object())
            {
                return false;
            }
            const int hours = aJson.value("hours", 0);
            const int minutes = aJson.value("minutes", 0);
            const int seconds = aJson.value("seconds", 0);
            aOutTime = std::chrono::hours(hours) + std::chrono::minutes(minutes) + std::chrono::seconds(seconds);
            return hours >= 0 && minutes >= 0 && seconds >= 0 && hours <= MAX_PART && minutes <= MAX_PART && seconds <= MAX_PART;
        }
    }

    SimulatorProfileLoader::SimulatorProfileLoader(const char* aProgramsDir)
        : myProgramsDir(aProgramsDir)
    {
        // Ensure directory path ends with separator
        if (!myProgramsDir.empty() && myProgramsDir.back() != '/')
        {
            myProgramsDir.append("/");
        }
    }

    bool SimulatorProfileLoader::LoadProfile(
        etl::string_view aName,
        HeatTreatFurnace::Furnace::Profile& aOutProfile)
    {
        const auto filePath = PrivGetPath(aName);
        if (filePath.empty())
        {
            return false;
        }

        // Try to open file
        std::ifstream file(filePath.c_str());
        if (!file.is_open())
        {
            return false;
        }

        try
        {
            nlohmann::json json;
            file >> json;

            // The UI identifies programs by file name
            aOutProfile.name.assign(aName.data(), aName.size());

            // Parse description (optional)
            if (json.contains("description"))
            {
                auto desc = json["description"].get<std::string>();
                aOutProfile.description = desc.c_str();
            }

            // Parse segments (required)
            if (!json.contains("segments") || !json["segments"].is_array())
            {
                return false;
            }

            aOutProfile.segments.clear();
            for (const auto& seg : json["segments"])
            {
                if (aOutProfile.segments.size() >= HeatTreatFurnace::Furnace::MAX_PROFILE_SEGMENTS)
                {
                    break;
                }

                HeatTreatFurnace::Furnace::ProfileSegment segment;

                // Target temperature (required)
                if (!seg.contains("target"))
                {
                    return false;
                }
                segment.target = seg["target"].get<float>();

                // Ramp time (required)
                if (!seg.contains("ramp_time") || !ParseTime(seg["ramp_time"], segment.rampTime))
                {
                    return false;
                }

                // Dwell time (required)
                if (!seg.contains("dwell_time") || !ParseTime(seg["dwell_time"], segment.dwellTime))
                {
                    return false;
                }

                aOutProfile.segments.push_back(segment);
            }

            if (aOutProfile.segments.empty())
            {
                return false;
            }

            return true;
        }
        catch (const nlohmann::json::exception&)
        {
            return false;
        }
    }

    void SimulatorProfileLoader::ListPrograms(HeatTreatFurnace::Communication::ProgramList& aOutPrograms)
    {
        aOutPrograms.clear();

        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(myProgramsDir.c_str(), error))
        {
            const std::string name = entry.path().filename().string();
            const auto size = entry.is_regular_file(error) ? entry.file_size(error) : 0U;
            if (aOutPrograms.full() || error || entry.path().extension() != EXTENSION.data() || PrivGetPath(name.c_str()).empty())
            {
                continue;
            }

            HeatTreatFurnace::Communication::ProgramInfo info;
            info.name = name.c_str();
            info.size = static_cast<uint32_t>(size);

            std::ifstream file(entry.path());
            const auto json = nlohmann::json::parse(file, nullptr, false);
            if (json.is_object() && json.contains("description") && json["description"].is_string())
            {
                std::string description = json["description"].get<std::string>();
                if (description.size() > info.description.max_size())
                {
                    // Don't cut a UTF-8 character in half
                    std::size_t length = info.description.max_size();
                    while (length > 0U && (static_cast<unsigned char>(description[length]) & 0xC0U) == 0x80U)
                    {
                        --length;
                    }
                    description.resize(length);
                }
                info.description = description.c_str();
            }
            aOutPrograms.push_back(info);
        }

        std::sort(aOutPrograms.begin(), aOutPrograms.end(),
                  [](const auto& aFirst, const auto& aSecond) { return aFirst.name < aSecond.name; });
    }

    bool SimulatorProfileLoader::ReadProgram(
        etl::string_view aName,
        HeatTreatFurnace::Communication::ProgramContent& aOutContent)
    {
        const auto filePath = PrivGetPath(aName);
        std::ifstream file(filePath.c_str(), std::ios::binary);
        if (filePath.empty() || !file.is_open())
        {
            return false;
        }

        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (text.size() > aOutContent.max_size())
        {
            return false;
        }
        aOutContent.assign(text.data(), text.size());
        return true;
    }

    etl::string<Config::MAX_PATH_LENGTH> SimulatorProfileLoader::PrivGetPath(etl::string_view aName) const
    {
        etl::string<Config::MAX_PATH_LENGTH> path;
        etl::string_view baseName = aName;
        if (baseName.ends_with(EXTENSION))
        {
            baseName.remove_suffix(EXTENSION.size());
        }

        // Names come from the network, so keep them inside the programs directory
        const bool isAllowed = !baseName.empty() && (baseName.find('/') == etl::string_view::npos)
            && (aName.size() <= HeatTreatFurnace::Furnace::MAX_PROFILE_NAME_LEN);
        if (isAllowed && (myProgramsDir.size() + baseName.size() + EXTENSION.size() <= path.max_size()))
        {
            path = myProgramsDir;
            path.append(baseName.data(), baseName.size());
            path.append(EXTENSION.data(), EXTENSION.size());
        }
        return path;
    }
} // namespace Simulator
