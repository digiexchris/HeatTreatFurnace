#ifndef HEATTREATFURNACE_FURNACE_FURNACE_FSM_HPP
#define HEATTREATFURNACE_FURNACE_FURNACE_FSM_HPP

#include "EventQueueManager.hpp"
#include "Types.hpp"
#include "Furnace/StateId.hpp"
#include "Log/LogService.hpp"
#include "Heater/IHeaterController.hpp"
#include "Furnace/Mode/OffState.hpp"
#include "Manual/ManualState.hpp"
#include "Manual/ManualOnState.hpp"
#include "Manual/ManualOffState.hpp"
#include "Furnace/Mode/ErrorState.hpp"
#include "Furnace/Profile/Profile.hpp"
#include "Furnace/Profile/ProfileLoadedState.hpp"
#include "Furnace/Profile/ProfileRunningState.hpp"
#include "Furnace/Profile/ProfileStoppedState.hpp"
#include "Furnace/Profile/ProfileCompletedState.hpp"

#include <etl/fsm.h>
#include <type_traits>

namespace HeatTreatFurnace::Furnace
{
    inline constexpr etl::message_router_id_t FURNACE_FSM_ROUTER = 0;

    /**
     * @brief Main FSM class for furnace state management
     *
     * Derives from etl::fsm to handle state transitions automatically.
     * Overrides receive() to queue messages, then processes them via
     * etl::fsm::receive() during ProcessQueue().
     */
    class FurnaceFsm : public etl::fsm, public Log::Loggable
    {
    public:
        FurnaceFsm(Log::LogService& aLogger, Heater::IHeaterController& aHeater);

        ~FurnaceFsm() override = default;
        FurnaceFsm(const FurnaceFsm&) = delete;
        FurnaceFsm& operator=(const FurnaceFsm&) = delete;
        FurnaceFsm(FurnaceFsm&&) = delete;
        FurnaceFsm& operator=(FurnaceFsm&&) = delete;

        void Init();

        /**
         * @brief Post an event to the queue
         * @param aMsg Event message to post
         * @return true if posted successfully, false if queue is full
         *
         * If the event is EvtError, the queue is flushed and the error
         * is delivered directly to the FSM, bypassing the queue.
         */
        template <typename T>
        bool Post(T const& aMsg)
        {
            if constexpr (std::is_same_v<T, EvtError>)
            {
                PostInternal(aMsg);
                return true;
            }
            else
            {
                return myQueueManager.Post(aMsg);
            }
        }

        /// Discard pending events and deliver the error immediately
        void PostInternal(EvtError const& anError)
        {
            myQueueManager.Flush();
            etl::fsm::receive(anError);
        }

        /// Post an event raised by a state, which has no caller to report a full queue to
        template <typename T>
        void PostInternal(T const& aMsg)
        {
            if (!Post(aMsg))
            {
                Log(Log::LogLevel::Error, "FurnaceFsm", "Internal event dropped, the queue is full");
            }
        }

        /**
         * @brief Process all queued events in FIFO order
         *
         * Drains the event queue and delivers each event to the FSM via
         * etl::fsm::receive(), which routes to current state handlers.
         * Should be called regularly from the main loop.
         */
        void ProcessQueue();

        template <typename... Args>
        void SendLog(Log::LogLevel aLevel, BaseState& aState, const etl::string_view& aFormat, Args&&... aArgs)
        {
            Log(aLevel, aState.Name(), aFormat, std::forward<Args>(aArgs)...);
        }

        /**
         * @brief Get the current state ID
         * @return Current state identifier (mapped to Furnace::StateId)
         */
        [[nodiscard]] StateId GetCurrentState() const;

        /**
         * @brief Get the overflow counter from the queue manager
         * @return Number of events dropped due to queue overflow
         */
        [[nodiscard]] uint32_t GetOverflowCount() const noexcept;

        void RestartProfile()
        {
            myCurrentProfile.currentSegment = 0;
            myCurrentProfile.currentSegmentTime = std::chrono::seconds(0);
            myCurrentProfile.runCompleted = false;
        }

        void ClearProfile()
        {
            myCurrentProfile.isValid = false;
            myCurrentProfile.runCompleted = false;
        }

        void SetProfileCompleted()
        {
            myCurrentProfile.runCompleted = true;
        }

        Profile GetCurrentProfile() { return myCurrentProfile; }

        bool IsProfileSet() { return myCurrentProfile.isValid; }

        void LoadProfile(const Profile& aProfile)
        {
            myCurrentProfile = aProfile;
            myCurrentProfile.isValid = true;
            myCurrentProfile.runCompleted = false;
        }

    private:
        enum class ProfileUpdateResult : uint8_t
        {
            START,
            HOLD,
            INCREASE,
            DECREASE,
            END,
            ERROR
        };

        ProfileUpdateResult UpdateNextProfileTempTarget();
        bool IsHeaterOn() const;
        void SetHeaterOn();
        void SetHeaterOff();
        void SetHeaterTarget(float aTargetTemp);

        //This changes the next segment and segment position that will be executed by the next UpdateNextProfileTempTarget().
        bool SetCurrentProfileCurrentSegment(uint16_t aSegment, std::chrono::seconds aSegmentTimePosition);

        void HandleProfileCompleted(ProfileUpdateResult aResult, BaseState& aState)
        {
            if (aResult == FurnaceFsm::ProfileUpdateResult::END)
            {
                const EvtProfileStop evt;
                PostInternal(evt);
                SendLog(Log::LogLevel::Debug, aState, "Program completed");
            }
        }

        Profile myCurrentProfile;

        EventQueueManager myQueueManager;
        Heater::IHeaterController& myHeater;
        etl::fsm_state_pack<OffState,
                            ErrorState,
                            ProfileState,
                            ProfileLoadedState,
                            ProfileRunningState,
                            ProfileCompletedState,
                            ProfileStoppedState,
                            ManualState,
                            ManualOffState,
                            ManualOnState
        > myStatePack;

        friend class ProfileRunningState;
        friend class ProfileState;
        friend class ProfileCompletedState;
        friend class ProfileLoadedState;
        friend class ManualState;
        friend class ManualOnState;
        friend class ManualOffState;
        friend class OffState;
        friend class ErrorState;
    };
} // namespace HeatTreatFurnace::FSM

#endif // HEATTREATFURNACE_FURNACE_FURNACE_FSM_HPP
