#ifndef HEATTREATFURNACE_COMMUNICATION_ISTATE_PROVIDER_HPP
#define HEATTREATFURNACE_COMMUNICATION_ISTATE_PROVIDER_HPP

#include "Communication/Generated/furnace_generated.h"
#include <etl/string.h>
#include <etl/vector.h>
#include <optional>

namespace HeatTreatFurnace::Communication
{
    /**
     * @brief Struct holding current furnace state for FlatBuffers State message
     */
    struct LastRunData
    {
        int64_t endTimeMs = 0; ///< Since 1970, or 0 if unknown
        uint32_t timeSeconds = 0U;
        float energy = 0.0f; ///< kWh, only valid if hasEnergy is set
        bool hasEnergy = false;
        bool isEdited = false;
    };

    inline constexpr size_t MAX_CONDITIONS = 8U;

    struct FurnaceStateData
    {
        // Largest first, so that nothing is lost to padding
        int64_t progStartMs = 0;
        int64_t progEndMs = 0;
        int64_t currTimeMs = 0; ///< Since 1970, or 0 if unknown
        int64_t clockMs = 0; ///< See Storage::FurnaceClock
        ::Furnace::TimeSource timeSource = ::Furnace::TimeSource::None;
        bool hasSimulatedInternet = false;
        int64_t startTimeMs = 0; ///< Of the run or manual hold, or 0 if unknown
        std::optional<LastRunData> lastRun; ///< Of the loaded profile
        etl::string<64> profileName;
        etl::string<64> step;
        etl::string<300> errorMessage;
        float kilnTemp = 0.0f;
        float setTemp = 0.0f;
        float boardTemp = 0.0f;
        float caseTemp = 0.0f;
        float tempChange = 0.0f;
        float timeScale = 1.0f;
        uint32_t allowedCommands = 0U;
        float elementCurrent = 0.0f;
        uint16_t lastFaultCode = 0;
        uint32_t ssrReportNumber = 0;
        uint32_t ssrReportMs = 0;
        uint32_t ssrOnMs = 0;
        float ssrOnCurrent = 0.0f;
        uint32_t simulatedFaults = 0U;
        etl::vector<float, MAX_CONDITIONS> simulatedConditions; ///< One for each SimulatedCondition
        float energy = 0.0f; ///< kWh
        float powerKw = 0.0f; ///< Only valid if the voltage is known and the current is calibrated
        uint32_t runSeconds = 0U;
        uint32_t runWaitingSeconds = 0U;
        uint32_t holdSeconds = 0U;
        float restoredKilnTemp = 0.0f;
        uint32_t placeSeconds = 0U;
        uint32_t stoppedPlaceSeconds = 0U; ///< Only valid if hasStoppedPlace is set
        uint32_t profileLengthSeconds = 0U;
        uint32_t pauseLeftSeconds = 0U;
        float ageingPercent = 0.0f;
        int16_t driftPercent = 0; ///< 0 if there is nothing to tell the user
        uint16_t faultCode = 0U;
        ::Furnace::Equipment equipment = ::Furnace::Equipment::Furnace;
        ::Furnace::FurnaceMode mode = ::Furnace::FurnaceMode::Off;
        ::Furnace::ProfileSubState profileState = ::Furnace::ProfileSubState::None;
        ::Furnace::ManualSubState manualState = ::Furnace::ManualSubState::Off;
        uint8_t heatPercent = 0;
        bool isSimulator = false;
        bool isWaitingForTemperature = false;
        bool isK1Closed = false;
        bool isK2Closed = false;
        bool isCurrentCalibrated = false;
        uint8_t selfTestStep = 0U;
        bool isRestored = false;
        uint8_t placeSegment = 0U;
        bool hasStoppedPlace = false;
        bool isRunEnded = false;
        bool isVoltageKnown = false;
        bool isLearningCurrent = false;
        bool isLidSwitchFitted = false;
        bool isLidOpen = false;
        bool hasLidTimedOut = false;
    };

    /**
     * @brief Abstract interface for providing current furnace state
     *
     * Used by message handlers to build State response messages.
     * Implementations:
     * - Real implementation uses FillState on the control snapshot, then adds the time
     * - Mock implementation returns hardcoded placeholder values for tests
     */
    class IStateProvider
    {
    public:
        virtual ~IStateProvider() = default;
        IStateProvider(const IStateProvider&) = delete;
        IStateProvider& operator=(const IStateProvider&) = delete;
        IStateProvider(IStateProvider&&) = delete;
        IStateProvider& operator=(IStateProvider&&) = delete;

        /**
         * @brief Get current furnace state data
         * @return FurnaceStateData populated with current values
         */
        virtual FurnaceStateData GetCurrentState() const = 0;

    protected:
        IStateProvider() = default;
    };
} // namespace HeatTreatFurnace::Communication

#endif // HEATTREATFURNACE_COMMUNICATION_ISTATE_PROVIDER_HPP
