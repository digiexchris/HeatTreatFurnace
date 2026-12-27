#pragma once

#include "App/FirmwareVersion.hpp"
#include "Communication/ISystemInfo.hpp"
#include "Storage/IFileStore.hpp"

#include <etl/to_string.h>

#include <chrono>
#include <string>

namespace Simulator
{
    /// The few details that mean something in the simulator
    class SimulatorSystemInfo : public HeatTreatFurnace::Communication::ISystemInfo
    {
    public:
        explicit SimulatorSystemInfo(HeatTreatFurnace::Storage::IFileStore& aStore)
            : myStore(aStore)
        {
        }

        void WriteJson(etl::istring& aJson) override
        {
            const auto space = myStore.GetSpace();
            const auto uptime = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - myStart);
            aJson = "{\"VERSION\":\"";
            aJson.append(myVersion.c_str());
            aJson.append("\",\"UPTIME_S\":");
            etl::to_string(static_cast<int64_t>(uptime.count()), aJson, true);
            aJson.append(",\"TOTAL_KB\":");
            etl::to_string(space.total / 1024U, aJson, true);
            aJson.append(",\"USED_KB\":");
            etl::to_string((space.total - space.free) / 1024U, aJson, true);
            aJson.append("}");
        }

        [[nodiscard]] const char* GetVersion() const override { return myVersion.c_str(); }

        /// The firmware restarted. After an update it has a new version, although the simulator still runs the same code
        void OnReboot()
        {
            ++myUpdates;
            myVersion = std::string(HeatTreatFurnace::App::GetFirmwareVersion()) + "-update" + std::to_string(myUpdates);
            myStart = std::chrono::steady_clock::now();
        }

    private:
        std::string myVersion = HeatTreatFurnace::App::GetFirmwareVersion();
        int myUpdates = 0;
        HeatTreatFurnace::Storage::IFileStore& myStore;
        std::chrono::steady_clock::time_point myStart = std::chrono::steady_clock::now();
    };
}
