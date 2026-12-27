#include "ProfileStoppedState.hpp"
#include "../StateId.hpp"
#include "Furnace/FurnaceFsm.hpp"
#include <etl/fsm.h>

namespace HeatTreatFurnace::Furnace
{
    etl::fsm_state_id_t ProfileStoppedState::on_enter_state()
    {
        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Entered STOPPED state");
        return No_State_Change;
    }

    void ProfileStoppedState::on_exit_state()
    {
        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Exiting STOPPED state");
    }

    etl::fsm_state_id_t ProfileStoppedState::on_event(EvtModeOff const&)
    {
        return STATE_OFF;
    }

    etl::fsm_state_id_t ProfileStoppedState::on_event(EvtModeManual const&)
    {
        return STATE_MANUAL;
    }

    etl::fsm_state_id_t ProfileStoppedState::on_event(EvtProfileStart const&)
    {
        return STATE_PROFILE_RUNNING;
    }

    etl::fsm_state_id_t ProfileStoppedState::on_event(EvtProfileLoad const& anEvent)
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileLoad");

        fsm.LoadProfile(anEvent.profile);

        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Profile loaded, transitioning to PROFILE");
        return STATE_PROFILE;
    }

    etl::fsm_state_id_t ProfileStoppedState::on_event(EvtProfileClear const&)
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileClear");

        fsm.ClearProfile();

        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Program cleared, returning to Profile");
        return STATE_PROFILE;
    }

    etl::fsm_state_id_t ProfileStoppedState::on_event(EvtError const& anEvent)
    {
        get_fsm_context().SendLog(Log::LogLevel::Error, *this, "Received EvtError: {}", anEvent.msg);

        return STATE_ERROR;
    }

    etl::fsm_state_id_t ProfileStoppedState::on_event_unknown(etl::imessage const& aMsg)
    {
        get_fsm_context().SendLog(Log::LogLevel::Warn, *this, "Received unknown event with ID: {}", static_cast<int>(aMsg.get_message_id()));
        return No_State_Change;
    }

    StateName ProfileStoppedState::Name() const
    {
        return "ProfileStoppedState";
    }
} // namespace HeatTreatFurnace::FSM

