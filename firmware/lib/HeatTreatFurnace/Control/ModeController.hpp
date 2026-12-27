#ifndef HEATTREATFURNACE_CONTROL_MODE_CONTROLLER_HPP
#define HEATTREATFURNACE_CONTROL_MODE_CONTROLLER_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"
#include "Control/ProfileRunner.hpp"

#include <optional>

namespace HeatTreatFurnace::Control
{
    /**
     * @brief Tracks what the operator wants, and turns it into a target temperature or none
     *
     * Implements the state table in firmware/docs/control-architecture.md, section 2.
     */
    class ModeController
    {
    public:
        explicit ModeController(const ControlConfig& aConfig);

        /// Call only while nothing is heating
        void SetConfig(const ControlConfig& aConfig);

        /// Bring back a run saved before a restart, without starting it. Returns false if it isn't valid
        bool Restore(const Furnace::Profile& aProfile, const RunPlace& aPlace);

        /// The only list of what each state accepts. Used both to refuse commands and to tell the UI what to offer
        [[nodiscard]] static CommandSet GetAllowed(State aState);
        /// The same, without those that would start heating while the furnace is switched off at its ON button
        [[nodiscard]] static CommandSet GetAvailable(State aState, bool anIsK2Closed);

        /// Handles every command except ClearFault, CalibrateCurrent, and Configure. Load needs a profile
        Result Apply(const Command& aCommand, const Furnace::Profile* aProfile, bool anIsK2Closed);

        /// The power self-test passed, so heating can begin
        void OnCheckPassed(float aKilnTemp);
        void OnFault();
        void OnFaultCleared();
        /// Same as the Stop command
        void Stop();

        /**
         * @brief Get the target for this cycle
         * @param anElapsed Time to move the profile clock on by, or zero while the kiln is outside the temperature band
         * @return The target, or no value if nothing should heat
         */
        std::optional<float> Update(Millis anElapsed);

        [[nodiscard]] State GetState() const;
        [[nodiscard]] bool IsChecking() const;
        [[nodiscard]] bool IsHeating() const;
        [[nodiscard]] ProfileRunner::Progress GetProgress() const;
        [[nodiscard]] const ProfileRunner& GetRunner() const&;
        void GetRunner() const&& = delete;

        /// Count element current, in amp-seconds, towards the run or manual hold
        void AddCharge(double anAmount);
        /// Amp-seconds used by the latest manual hold
        [[nodiscard]] double GetHoldCharge() const;
        [[nodiscard]] bool IsManual() const;

    private:
        Result PrivLoad(const Furnace::Profile* aProfile);
        Result PrivStart(const Command& aCommand);
        Result PrivSetTemp(float aTarget);
        void PrivSelectProfile();
        [[nodiscard]] bool PrivIsTargetValid(float aTarget) const;
        [[nodiscard]] bool PrivIsProfileValid(const Furnace::Profile& aProfile) const;
        [[nodiscard]] static bool PrivIsProfileState(State aState);
        [[nodiscard]] static bool PrivIsManualState(State aState);

        ProfileRunner myRunner;
        ControlConfig myConfig;
        std::optional<ProfileRunner::Position> myStartPosition;
        double myHoldCharge = 0.0;
        float myManualTarget = 0.0F;
        State myState = State::Off;
        State myStateBeforeCheck = State::Off;
    };
}

#endif // HEATTREATFURNACE_CONTROL_MODE_CONTROLLER_HPP
