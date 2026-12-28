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
        /// The same, without those that would start heating while the furnace is switched off at its ON button, or its lid is open
        [[nodiscard]] static CommandSet GetAvailable(State aState, bool anIsK2Closed, bool anIsLidClosed);

        /// Handles every command except ClearFault, CalibrateCurrent, LearnCurrent, and Configure. Load needs a profile
        Result Apply(const Command& aCommand, const Furnace::Profile* aProfile, bool anIsK2Closed);

        /// Call every cycle, before Apply. An open lid pauses heating at once; closing it checks the power again and carries on
        void UpdateLid(bool anIsClosed, Millis anElapsed);
        /// False only while a lid switch is fitted and says it's open
        [[nodiscard]] bool IsLidSwitchFitted() const;
        [[nodiscard]] bool IsLidClosed() const;
        [[nodiscard]] bool IsPaused() const;
        /// Time left before a pause turns into a stop
        [[nodiscard]] Millis GetPauseTimeLeft() const;
        /// The lid was open for too long, so the last run or hold was stopped
        [[nodiscard]] bool HasLidTimedOut() const;

        /// The power self-test passed, so heating can begin
        void OnCheckPassed();
        void OnFault();
        void OnFaultCleared();
        /// Same as the Stop command
        void Stop();

        /**
         * @brief Get the target for this cycle
         * @param anElapsed Time to move the profile clock on by. It waits while the kiln is too far from the target
         * @param aKilnTemp Measured kiln temperature
         * @return The target, or no value if nothing should heat
         */
        std::optional<float> Update(Millis anElapsed, float aKilnTemp);

        [[nodiscard]] State GetState() const;
        /// True while the profile clock waits for the kiln to get closer to its target
        [[nodiscard]] bool IsWaiting() const;
        [[nodiscard]] bool IsChecking() const;
        [[nodiscard]] bool IsHeating() const;
        [[nodiscard]] ProfileRunner::Progress GetProgress() const;
        [[nodiscard]] const ProfileRunner& GetRunner() const&;
        void GetRunner() const&& = delete;

        /// Count real time, and element current in amp-seconds, towards the run or manual hold. Call every cycle
        void AddUsage(Millis anElapsed, double aCharge);
        /// Correct what was counted so far, after calibrating the current sensor
        void ScaleUsage(double aFactor);
        /// Amp-seconds used by the latest manual hold
        [[nodiscard]] double GetHoldCharge() const;
        /// Real time since it began, or how long it lasted
        [[nodiscard]] Millis GetHoldTime() const;
        /// Changes whenever a manual hold begins, but not after a pause. 0 until the first one
        [[nodiscard]] std::uint32_t GetHoldNumber() const;
        [[nodiscard]] bool IsManual() const;

    private:
        Result PrivLoad(const Furnace::Profile* aProfile);
        Result PrivStart();
        Result PrivJump(std::uint32_t someSeconds);
        void PrivPause();
        Result PrivSetTemp(float aTarget);
        void PrivSelectProfile();
        void PrivUpdateWaiting(float aKilnTemp);
        [[nodiscard]] bool PrivIsTargetValid(float aTarget) const;
        [[nodiscard]] bool PrivIsProfileValid(const Furnace::Profile& aProfile) const;
        [[nodiscard]] static bool PrivIsProfileState(State aState);
        [[nodiscard]] static bool PrivIsManualState(State aState);

        ProfileRunner myRunner;
        ControlConfig myConfig;
        double myHoldCharge = 0.0;
        Millis myHoldTime{0};
        std::uint32_t myHoldNumber = 0U;
        Millis myLidOpenTime{0};
        Millis myLidClosedTime{0};
        float myManualTarget = 0.0F;
        bool myIsLidClosed = true;
        bool myHasLidTimedOut = false;
        bool myIsWaiting = true;
        bool myIsHoldPaused = false; ///< Heating again continues the same hold
        State myState = State::Off;
        State myStateBeforeCheck = State::Off;
    };
}

#endif // HEATTREATFURNACE_CONTROL_MODE_CONTROLLER_HPP
