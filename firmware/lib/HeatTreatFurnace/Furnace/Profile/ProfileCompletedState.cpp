#include "ProfileCompletedState.hpp"
#include "../StateId.hpp"
#include "Furnace/FurnaceFsm.hpp"

namespace HeatTreatFurnace::Furnace
{
    etl::fsm_state_id_t ProfileCompletedState::on_enter_state()
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Info, *this, "Entered COMPLETED state");
        return No_State_Change;
    }

    void ProfileCompletedState::on_exit_state()
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Info, *this, "Exiting COMPLETED state");
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event(EvtModeOff const&)
    {
        return STATE_OFF;
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event(EvtModeManual const&)
    {
        auto& fsm = get_fsm_context();
        fsm.SetProfileCompleted();
        return STATE_MANUAL;
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event(EvtProfileStart const&)
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileStart with a completed profile, restarting");
        fsm.RestartProfile();
        return STATE_PROFILE_RUNNING;
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event(EvtProfileClear const&)
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileClear");
        fsm.ClearProfile();
        fsm.SendLog(Log::LogLevel::Info, *this, "Program cleared, returning to PROFILE");
        return STATE_PROFILE;
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event(EvtProfileLoad const& anEvent)
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileLoad");
        fsm.LoadProfile(anEvent.profile);
        return STATE_PROFILE_LOADED;
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event(EvtError const&)
    {
        return STATE_ERROR;
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event_unknown(etl::imessage const& aMsg)
    {
        get_fsm_context().SendLog(Log::LogLevel::Warn, *this, "Received unknown event with ID: {}", static_cast<int>(aMsg.get_message_id()));
        return No_State_Change;
    }

    etl::fsm_state_id_t ProfileCompletedState::on_event(EvtProfileSetNextSegment const& anEvent)
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileSetNextSegment");
        if (!fsm.SetCurrentProfileCurrentSegment(anEvent.segmentIndex, anEvent.segmentTime))
        {
            fsm.SendLog(Log::LogLevel::Warn, *this, "Segment {} is outside the profile, ignored", anEvent.segmentIndex);
        }
        return STATE_PROFILE_LOADED;
    }

    StateName ProfileCompletedState::Name() const
    {
        return "ProfileCompletedState";
    }
} // namespace HeatTreatFurnace::FSM

