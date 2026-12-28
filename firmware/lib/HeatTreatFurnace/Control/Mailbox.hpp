#ifndef HEATTREATFURNACE_CONTROL_MAILBOX_HPP
#define HEATTREATFURNACE_CONTROL_MAILBOX_HPP

#include "Control/ControlConfig.hpp"
#include "Control/ControlTypes.hpp"
#include "Control/PowerSelfTest.hpp"
#include "Furnace/Profile/Profile.hpp"

#include <etl/queue.h>
#include <etl/string.h>
#include <mutex>

namespace HeatTreatFurnace::Control
{
    struct Snapshot
    {
        Readings readings;
        etl::string<Furnace::MAX_PROFILE_NAME_LEN> profileName;
        Millis segmentElapsed{0};
        Millis profileElapsed{0};
        Millis profileLength{0};
        std::optional<Millis> stoppedAt; ///< Where the run in progress would resume, even if the place has been moved since
        float targetTemp = 0.0F; ///< Only valid if hasTarget is set
        float power = 0.0F;
        float elementCurrent = 0.0F; ///< Amps while the SSR is on during heating, otherwise what the sensor reads now
        std::uint16_t segment = 0U; ///< 1-based, 0 if no run is in progress
        std::uint16_t placeSegment = 0U; ///< 1-based, where the run is or would start. 0 if nothing is loaded
        std::uint16_t segmentCount = 0U;
        CommandSet allowed = 0U;
        FaultCode fault = FaultCode::None;
        FaultCode followingFault = FaultCode::None;
        FaultRecord faultRecord; ///< The latest since startup. Its code is None if there hasn't been one
        Calibration calibration;
        ElementReport elements;
        float expectedCurrent = 0.0F; ///< Amps while the SSR is on, at this temperature. The best estimate there is
        bool isLearningCurrent = false; ///< Heating at a temperature whose current isn't in the table yet
        Totals totals;
        SsrReport ssrReport;
        RunPlace place; ///< Of the loaded profile
        double holdCharge = 0.0; ///< Amp-seconds used by the latest manual hold
        Millis holdTime{0}; ///< Real time since it began, or how long it lasted
        std::uint32_t profileNumber = 0U; ///< Changes whenever a profile is loaded or cleared
        std::uint32_t runNumber = 0U; ///< Changes whenever a run begins, but not when it's resumed
        std::uint32_t jumpNumber = 0U; ///< Changes with every jump
        std::uint32_t holdNumber = 0U; ///< Changes whenever a manual hold begins, but not after a pause
        Millis pauseTimeLeft{0}; ///< Before a pause turns into a stop
        std::uint32_t failedSsrChecks = 0U; ///< Since startup
        State state = State::Off;
        PowerSelfTest::Step selfTestStep = PowerSelfTest::Step::Idle;
        PowerRequest outputs;
        bool isValid = false; ///< False until the first control cycle
        bool hasTarget = false;
        bool isWaitingForTemperature = false;
        bool isLidSwitchFitted = true;
        bool isLidClosed = true;
        bool hasLidTimedOut = false; ///< The last run or hold was stopped because of it
    };

    /// Everything shared between the control task and the network task
    class Mailbox
    {
    public:
        static constexpr std::size_t MAX_COMMANDS = 8U;

        // Network side
        /// Returns false if the queue is full. Use SubmitLoad and SubmitSettings for the Load and Configure commands
        [[nodiscard]] bool Submit(const Command& aCommand);
        /// Returns false if the queue is full or an earlier profile is still waiting
        [[nodiscard]] bool SubmitLoad(std::uint32_t aTicket, const Furnace::Profile& aProfile);
        /// Returns false if the queue is full or earlier settings are still waiting
        [[nodiscard]] bool SubmitSettings(std::uint32_t aTicket, const ControlSettings& someSettings,
                                          const std::optional<Measurements>& someMeasurements = std::nullopt);
        [[nodiscard]] bool TakeReply(Reply& aReply);
        [[nodiscard]] Snapshot GetSnapshot() const;
        /// Copy the loaded profile. It has no segments if nothing is loaded
        void GetProfile(Furnace::Profile& aProfile) const;

        // Control side
        [[nodiscard]] bool TakeCommand(Command& aCommand, Furnace::Profile& aProfile);
        /// The settings for the Configure command that was just taken
        [[nodiscard]] ControlSettings TakeSettings();
        /// The same, for the measurements that came with them. Call it first
        [[nodiscard]] std::optional<Measurements> TakeMeasurements();
        void PublishProfile(const Furnace::Profile& aProfile);
        void PostReply(const Reply& aReply);
        void Publish(const Snapshot& aSnapshot);

    private:
        /// Reserve space for a command and its reply
        [[nodiscard]] bool PrivReserve();
        void PrivPush(CommandId anId, std::uint32_t aTicket);

        mutable std::mutex myMutex;
        etl::queue<Command, MAX_COMMANDS> myCommands;
        etl::queue<Reply, MAX_COMMANDS> myReplies;
        Furnace::Profile myWaitingProfile;
        Furnace::Profile myLoadedProfile;
        ControlSettings myWaitingSettings;
        std::optional<Measurements> myWaitingMeasurements;
        Snapshot mySnapshot;
        std::size_t myReservedCount = 0U; ///< Commands accepted whose replies haven't been collected
        bool myHasWaitingProfile = false;
        bool myHasWaitingSettings = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_MAILBOX_HPP
