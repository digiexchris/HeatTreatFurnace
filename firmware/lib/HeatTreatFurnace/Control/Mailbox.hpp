#ifndef HEATTREATFURNACE_CONTROL_MAILBOX_HPP
#define HEATTREATFURNACE_CONTROL_MAILBOX_HPP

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
        etl::string<Furnace::MAX_PROFILE_NAME_LEN> programName;
        Millis segmentElapsed{0};
        Millis programElapsed{0};
        Millis programLength{0};
        float targetTemp = 0.0F; ///< Only valid if hasTarget is set
        float power = 0.0F;
        std::uint16_t segment = 0U; ///< 1-based, 0 if no run is in progress
        std::uint16_t segmentCount = 0U;
        CommandSet allowed = 0U;
        FaultCode fault = FaultCode::None;
        FaultCode followingFault = FaultCode::None;
        FaultRecord faultRecord; ///< Only valid with a fault
        Calibration calibration;
        std::uint32_t failedSsrChecks = 0U; ///< Since startup
        State state = State::Off;
        PowerSelfTest::Step selfTestStep = PowerSelfTest::Step::Idle;
        PowerRequest outputs;
        bool isValid = false; ///< False until the first control cycle
        bool hasTarget = false;
        bool isWaitingForTemperature = false;
    };

    /// Everything shared between the control task and the network task
    class Mailbox
    {
    public:
        static constexpr std::size_t MAX_COMMANDS = 8U;

        // Network side
        /// Returns false if the queue is full. Use SubmitLoad for the Load command
        [[nodiscard]] bool Submit(const Command& aCommand);
        /// Returns false if the queue is full or an earlier program is still waiting
        [[nodiscard]] bool SubmitLoad(std::uint32_t aTicket, const Furnace::Profile& aProfile);
        [[nodiscard]] bool TakeReply(Reply& aReply);
        [[nodiscard]] Snapshot GetSnapshot() const;

        // Control side
        [[nodiscard]] bool TakeCommand(Command& aCommand, Furnace::Profile& aProfile);
        void PostReply(const Reply& aReply);
        void Publish(const Snapshot& aSnapshot);

    private:
        /// Reserve space for a command and its reply
        [[nodiscard]] bool PrivReserve();

        mutable std::mutex myMutex;
        etl::queue<Command, MAX_COMMANDS> myCommands;
        etl::queue<Reply, MAX_COMMANDS> myReplies;
        Furnace::Profile myWaitingProfile;
        Snapshot mySnapshot;
        std::size_t myReservedCount = 0U; ///< Commands accepted whose replies haven't been collected
        bool myHasWaitingProfile = false;
    };
}

#endif // HEATTREATFURNACE_CONTROL_MAILBOX_HPP
