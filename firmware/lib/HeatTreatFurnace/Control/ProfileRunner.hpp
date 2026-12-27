#ifndef HEATTREATFURNACE_CONTROL_PROFILE_RUNNER_HPP
#define HEATTREATFURNACE_CONTROL_PROFILE_RUNNER_HPP

#include "Control/ControlTypes.hpp"
#include "Furnace/Profile/Profile.hpp"

namespace HeatTreatFurnace::Control
{
    /// Holds the loaded program and works out its target at the current point in the run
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
            Millis programElapsed{0};
            Millis programLength{0};
            std::uint16_t segment = 0U; ///< 1-based, 0 if no run is in progress
            std::uint16_t segmentCount = 0U;
        };

        /// The profile must have at least one segment
        void Load(const Furnace::Profile& aProfile);
        void Clear();

        /// Bring back a program and place saved before a restart. Returns false, and changes nothing, if they don't fit together
        bool Restore(const Furnace::Profile& aProfile, const RunPlace& aPlace);

        /// Begin a run at a position, or at the start of the program by default
        void Begin(const Position& aPosition, float aKilnTemp);

        /// Move the clock on by the elapsed time and return the target. Pass zero to hold the clock
        float Advance(Millis anElapsed);

        /// Position for a 1-based segment number. Returns false if there is no such segment
        [[nodiscard]] bool FindSegment(std::uint16_t aNumber, Position& aPosition) const;

        /// Position for a minute counted from the start of the program. Returns false if it's past the end
        [[nodiscard]] bool FindMinute(std::uint16_t aMinute, Position& aPosition) const;

        [[nodiscard]] bool IsLoaded() const;
        /// True from Begin until the run completes or the program is replaced
        [[nodiscard]] bool IsInProgress() const;
        [[nodiscard]] bool IsCompleted() const;
        [[nodiscard]] Progress GetProgress() const;
        [[nodiscard]] RunPlace GetPlace() const;
        [[nodiscard]] const Furnace::Profile& GetProfile() const&;
        void GetProfile() const&& = delete;

        void AddCharge(double anAmount);
        /// Changes whenever a program is loaded or cleared. 0 until the first one
        [[nodiscard]] std::uint32_t GetProgramNumber() const;
        /// Changes whenever a run begins, but not when it's resumed. 0 until the first one
        [[nodiscard]] std::uint32_t GetRunNumber() const;

    private:
        [[nodiscard]] float PrivGetTarget() const;
        [[nodiscard]] static std::size_t PrivGetNext(std::size_t anIndex);
        [[nodiscard]] static Millis PrivGetLength(const Furnace::ProfileSegment& aSegment);

        Furnace::Profile myProfile;
        Position myPosition;
        double myCharge = 0.0;
        std::uint32_t myProgramNumber = 0U;
        std::uint32_t myRunNumber = 0U;
        float myRampStartTemp = 0.0F;
        bool myIsInProgress = false;
        bool myIsCompleted = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_PROFILE_RUNNER_HPP
