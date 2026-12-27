#ifndef HEATTREATFURNACE_CONTROL_POWER_SELF_TEST_HPP
#define HEATTREATFURNACE_CONTROL_POWER_SELF_TEST_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"

namespace HeatTreatFurnace::Control
{
    /**
     * @brief Proves that K1 and the SSR can each cut the power, before any heating
     *
     * Each step holds its outputs for the settling time, then checks the result. See "Power self-test" in
     * firmware/docs/control-architecture.md.
     */
    class PowerSelfTest
    {
    public:
        enum class Step : std::uint8_t
        {
            Idle,
            AllOff,
            K1Blocks,
            SsrOffBeforeK1,
            SsrBlocks,
            Heats,
            Passed,
            Failed
        };

        explicit PowerSelfTest(const ControlConfig& aConfig);

        /// Move the test on, starting it if it's idle. The settling time only counts once the outputs match GetRequest
        void Update(const Readings& aReadings, const PowerRequest& anOutputs, const CurrentLimits& aLimits, Millis anElapsed);
        void Reset();

        [[nodiscard]] Step GetStep() const;
        /// The step's number in control-architecture.md, from 1 to 4, or 0
        [[nodiscard]] static std::uint8_t GetNumber(Step aStep);
        [[nodiscard]] FaultCode GetFault() const;
        [[nodiscard]] PowerRequest GetRequest() const;

    private:
        void PrivFinishStep(const Readings& aReadings, const CurrentLimits& aLimits);
        void PrivFinish(FaultCode aFault, Step aNextStep);
        [[nodiscard]] Millis PrivGetSettleTime() const;

        ControlConfig myConfig;
        Millis myStepTime{0};
        FaultCode myFault = FaultCode::None;
        Step myStep = Step::Idle;
    };
}

#endif // HEATTREATFURNACE_CONTROL_POWER_SELF_TEST_HPP
