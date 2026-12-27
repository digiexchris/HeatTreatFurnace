#include "Furnace/FurnaceFsm.hpp"

namespace HeatTreatFurnace::Furnace
{
    FurnaceFsm::FurnaceFsm(Log::LogService& aLogger, Heater::IHeaterController& aHeater)
        : etl::fsm(FURNACE_FSM_ROUTER), Log::Loggable(aLogger), // Router ID 0
          myQueueManager(aLogger),
          myHeater(aHeater)
    {
    }

    void FurnaceFsm::Init()
    {
        set_states(myStatePack);
        start();
    }

    void FurnaceFsm::ProcessQueue()
    {
        myQueueManager.DrainQueue([this](etl::imessage const& aMsg)
        {
            // Call base class receive to route to state handlers
            etl::fsm::receive(aMsg);
        });
    }

    StateId FurnaceFsm::GetCurrentState() const
    {
        const etl::fsm_state_id_t stateId = get_state_id();
        return static_cast<StateId>(stateId);
    }

    uint32_t FurnaceFsm::GetOverflowCount() const noexcept
    {
        return myQueueManager.GetOverflowCount();
    }

    void FurnaceFsm::SetHeaterTarget(float aTargetTemp)
    {
        if (!myHeater.SetTargetTemp(aTargetTemp))
        {
            Log(Log::LogLevel::Error, "FurnaceFsm", "Heater refused target {}", aTargetTemp);
        }
    }

    bool FurnaceFsm::IsHeaterOn() const
    {
        return myHeater.IsEnabled();
    }

    void FurnaceFsm::SetHeaterOff()
    {
        if (!myHeater.Disable())
        {
            Log(Log::LogLevel::Error, "FurnaceFsm", "Heater failed to switch off");
        }
    }

    void FurnaceFsm::SetHeaterOn()
    {
        if (!myHeater.Enable())
        {
            Log(Log::LogLevel::Error, "FurnaceFsm", "Heater failed to switch on");
        }
    }

    FurnaceFsm::ProfileUpdateResult FurnaceFsm::UpdateNextProfileTempTarget()
    {
        return myCurrentProfile.runCompleted ? ProfileUpdateResult::END : ProfileUpdateResult::ERROR;
    }

    bool FurnaceFsm::SetCurrentProfileCurrentSegment(uint16_t aSegment, std::chrono::seconds aSegmentTimePosition)
    {
        if (aSegment > myCurrentProfile.segments.size())
        {
            //todo LOG
            return false;
        }

        const ProfileSegment& segment = myCurrentProfile.segments[aSegment];
        const std::chrono::seconds segmentLength = segment.rampTime + segment.dwellTime;
        if (aSegmentTimePosition.count() > segmentLength.count())
        {
            //todo LOG
            return false;
        }

        myCurrentProfile.currentSegment = aSegment;
        myCurrentProfile.currentSegmentTime = aSegmentTimePosition;
        myCurrentProfile.runCompleted = false;
        Log(Log::LogLevel::Info, "FurnaceFsm", "Next start is at segment {}, target {}", aSegment, segment.target);
        return true;
    }
} // namespace HeatTreatFurnace::FSM

