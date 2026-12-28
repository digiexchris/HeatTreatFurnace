#ifndef HEATTREATFURNACE_CONTROL_PROFILE_RUNNER_HPP
#define HEATTREATFURNACE_CONTROL_PROFILE_RUNNER_HPP

#include "Control/ControlTypes.hpp"
#include "Furnace/Profile/Profile.hpp"

#include <optional>

namespace HeatTreatFurnace::Control
{
    /// Holds the loaded profile and works out its target at the current point in the run
    class ProfileRunner
    {
    public:
        struct Position
        {
            Millis elapsed{0}; ///< Time into the segment
            std::size_t segment = 0U;
        };

        struct Progress
        {
            etl::string<Furnace::MAX_PROFILE_NAME_LEN> name;
            Millis segmentElapsed{0};
            Millis profileElapsed{0};
            Millis profileLength{0};
            std::optional<Millis> stoppedAt; ///< Where the run in progress would resume, even if the place has been moved since
            std::uint16_t segment = 0U; ///< 1-based, 0 if no run is in progress
            std::uint16_t placeSegment = 0U; ///< 1-based, wherever the place is. 0 if nothing is loaded
            std::uint16_t segmentCount = 0U;
        };

        /// The profile must have at least one segment
        void Load(const Furnace::Profile& aProfile);
        void Clear();

        /// Bring back a profile and place saved before a restart. Returns false, and changes nothing, if they don't fit together
        bool Restore(const Furnace::Profile& aProfile, const RunPlace& aPlace);

        /**
         * @brief Resume the run in progress, or begin one at the current place
         *
         * Moving the place keeps the same run, unless it's moved back to near the beginning
         */
        void Begin();

        /**
         * @brief Move to another place in the profile
         * @param anIsHeating False if the run is stopped, so that the place where it stopped is remembered
         */
        void Jump(const Position& aPosition, bool anIsHeating);

        /// Go back to the beginning, if the run has completed
        void Rewind();

        /// Move the clock on by the elapsed time and return the target. Pass zero to hold the clock
        float Advance(Millis anElapsed);

        /// The target at the current place
        [[nodiscard]] float GetTarget() const;
        /// The target at any place, which must come from FindTime
        [[nodiscard]] float GetTargetAt(const Position& aPosition) const;

        /// Position for a time counted from the start of the profile. Returns false if it's past the end
        [[nodiscard]] bool FindTime(Millis aTime, Position& aPosition) const;

        [[nodiscard]] bool IsLoaded() const;
        /// True from Begin until the run completes or the profile is replaced
        [[nodiscard]] bool IsInProgress() const;
        [[nodiscard]] bool IsCompleted() const;
        [[nodiscard]] Progress GetProgress() const;
        [[nodiscard]] RunPlace GetPlace() const;
        [[nodiscard]] const Furnace::Profile& GetProfile() const&;
        void GetProfile() const&& = delete;

        void AddCharge(double anAmount);
        void ScaleCharge(double aFactor);
        /// Count real time towards the run
        void AddRunTime(Millis anElapsed, bool anIsWaiting);
        /// Count real time while it's stopped, which ends the run after an hour
        void AddStoppedTime(Millis anElapsed);
        /// Changes whenever a profile is loaded or cleared. 0 until the first one
        [[nodiscard]] std::uint32_t GetProfileNumber() const;
        /// Changes whenever a run begins, but not when it's resumed. 0 until the first one
        [[nodiscard]] std::uint32_t GetRunNumber() const;
        /// Changes with every jump. 0 until the first one
        [[nodiscard]] std::uint32_t GetJumpNumber() const;

    private:
        [[nodiscard]] Millis PrivGetProfileLength() const;
        [[nodiscard]] bool PrivIsNearBeginning() const;
        void PrivResetRun();
        [[nodiscard]] static std::size_t PrivGetNext(std::size_t anIndex);
        [[nodiscard]] static Millis PrivGetLength(const Furnace::ProfileSegment& aSegment);
        /// Time from the start of the profile
        [[nodiscard]] Millis PrivGetTime(const Position& aPosition) const;

        Furnace::Profile myProfile;
        Position myPosition;
        std::optional<Position> myStoppedAt; ///< Set once the place is moved while a run is stopped
        double myCharge = 0.0;
        Millis myRunTime{0};
        Millis myWaitTime{0};
        Millis myStoppedTime{0};
        std::uint32_t myProfileNumber = 0U;
        std::uint32_t myRunNumber = 0U;
        std::uint32_t myJumpNumber = 0U;
        bool myIsMoved = false;
        bool myIsInProgress = false;
        bool myIsEnded = false;
        bool myIsCompleted = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_PROFILE_RUNNER_HPP
