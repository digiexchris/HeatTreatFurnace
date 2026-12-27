#ifndef HEATTREATFURNACE_COMMUNICATION_ISTATE_PROVIDER_HPP
#define HEATTREATFURNACE_COMMUNICATION_ISTATE_PROVIDER_HPP

#include "Communication/Generated/furnace_generated.h"
#include <etl/string.h>

namespace HeatTreatFurnace::Communication
{
    /**
     * @brief Struct holding current furnace state for FlatBuffers State message
     */
    struct FurnaceStateData
    {
        // Largest first, so that nothing is lost to padding
        int64_t progStartMs = 0;
        int64_t progEndMs = 0;
        int64_t currTimeMs = 0;
        etl::string<64> profileName;
        etl::string<64> step;
        etl::string<256> errorMessage;
        float kilnTemp = 0.0f;
        float setTemp = 0.0f;
        float envTemp = 0.0f;
        float caseTemp = 0.0f;
        float tempChange = 0.0f;
        float timeScale = 1.0f;
        uint32_t allowedCommands = 0U;
        float elementCurrent = 0.0f;
        uint32_t simulatedFaults = 0U;
        float energy = 0.0f; ///< kWh
        float restoredKilnTemp = 0.0f;
        uint32_t placeSeconds = 0U;
        uint32_t stoppedPlaceSeconds = 0U; ///< Only valid if hasStoppedPlace is set
        uint32_t profileLengthSeconds = 0U;
        uint32_t pauseLeftSeconds = 0U;
        uint16_t faultCode = 0U;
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
