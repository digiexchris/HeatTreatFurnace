#include "SimulatorSafetyStorage.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <utility>

namespace Simulator
{
    using HeatTreatFurnace::Control::SavedSafety;
    using HeatTreatFurnace::Storage::LoadResult;

    SimulatorSafetyStorage::SimulatorSafetyStorage(std::string aPath)
        : myPath(std::move(aPath))
    {
    }

    LoadResult SimulatorSafetyStorage::Load(SavedSafety& aSaved)
    {
        std::error_code error;
        if (myPath.empty() || !std::filesystem::exists(myPath, error))
        {
            return LoadResult::Nothing;
        }

        try
        {
            std::ifstream file(myPath);
            const auto json = nlohmann::json::parse(file);
            const auto& fault = json.at("fault");
            const auto& calibration = json.at("calibration");
            SavedSafety saved;
            saved.fault.code = static_cast<HeatTreatFurnace::Control::FaultCode>(fault.at("code").get<uint16_t>());
            saved.fault.timeMs = fault.at("time_ms").get<int64_t>();
            saved.fault.state = static_cast<HeatTreatFurnace::Control::State>(fault.at("state").get<uint8_t>());
            saved.fault.segment = fault.at("segment").get<uint16_t>();
            saved.fault.selfTestStep = fault.at("self_test_step").get<uint8_t>();
            saved.fault.targetTemp = fault.at("target_temp").get<float>();
            saved.fault.readings.kilnTemp = fault.at("kiln_temp").get<float>();
            saved.fault.readings.caseTemp = fault.at("case_temp").get<float>();
            saved.fault.readings.current = fault.at("current").get<float>();
            saved.fault.readings.isK1Closed = fault.at("k1_closed").get<bool>();
            saved.fault.readings.isK2Closed = fault.at("k2_closed").get<bool>();
            saved.fault.outputs.closeK1 = fault.at("k1_commanded").get<bool>();
            saved.fault.outputs.ssrOn = fault.at("ssr_commanded").get<bool>();
            saved.calibration.zero = calibration.at("zero").get<float>();
            saved.calibration.factor = calibration.at("factor").get<float>();
            saved.calibration.normalCurrent = calibration.at("normal_current").get<float>();
            saved.calibration.isCalibrated = calibration.at("calibrated").get<bool>();
            aSaved = saved;
            return LoadResult::Loaded;
        }
        catch (const nlohmann::json::exception&)
        {
            return LoadResult::Damaged;
        }
    }

    bool SimulatorSafetyStorage::Save(const SavedSafety& aSaved)
    {
        if (myPath.empty())
        {
            return true;
        }

        const auto& fault = aSaved.fault;
        const auto& calibration = aSaved.calibration;
        const nlohmann::json json = {
            {"fault", {
                {"code", static_cast<uint16_t>(fault.code)},
                {"message", HeatTreatFurnace::Control::ToText(fault.code)},
                {"time_ms", fault.timeMs},
                {"state", static_cast<uint8_t>(fault.state)},
                {"segment", fault.segment},
                {"self_test_step", fault.selfTestStep},
                {"target_temp", fault.targetTemp},
                {"kiln_temp", fault.readings.kilnTemp},
                {"case_temp", fault.readings.caseTemp},
                {"current", fault.readings.current},
                {"k1_closed", fault.readings.isK1Closed},
                {"k2_closed", fault.readings.isK2Closed},
                {"k1_commanded", fault.outputs.closeK1},
                {"ssr_commanded", fault.outputs.ssrOn}}},
            {"calibration", {
                {"zero", calibration.zero},
                {"factor", calibration.factor},
                {"normal_current", calibration.normalCurrent},
                {"calibrated", calibration.isCalibrated}}}};

        // Replace the file in one step, so a crash can't leave half of it
        const std::string temporary = myPath + ".tmp";
        {
            std::ofstream file(temporary, std::ios::trunc);
            file << json.dump(2) << '\n';
            if (!file.flush())
            {
                return false;
            }
        }
        std::error_code error;
        std::filesystem::rename(temporary, myPath, error);
        return !error;
    }
}
