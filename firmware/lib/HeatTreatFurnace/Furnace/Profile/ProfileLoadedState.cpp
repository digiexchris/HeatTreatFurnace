#include "ProfileLoadedState.hpp"
#include "Furnace/FurnaceFsm.hpp"
#include "Furnace/Events.hpp"
#include "Furnace/StateId.hpp"
#include "Log/LogService.hpp"


namespace HeatTreatFurnace::Furnace
{
    etl::fsm_state_id_t ProfileLoadedState::on_enter_state()
    {
        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Entered LOADED state");
        return No_State_Change;
    }

    void ProfileLoadedState::on_exit_state()
    {
        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Exiting LOADED state");
    }

    etl::fsm_state_id_t ProfileLoadedState::on_event(EvtProfileStart const&)
    {
        get_fsm_context().SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileStart");

        return STATE_PROFILE_RUNNING;
    }

    etl::fsm_state_id_t ProfileLoadedState::on_event(EvtProfileLoad const&)
    {
        get_fsm_context().SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileLoad, replacing current profile");

        // TODO: Replace the loaded profile with new profile
        // Profile is owned by FurnaceState, not FSM

        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Profile reloaded");
        return No_State_Change;
    }

    etl::fsm_state_id_t ProfileLoadedState::on_event(EvtProfileClear const&)
    {
        auto& fsm = get_fsm_context();

        fsm.SendLog(Log::LogLevel::Debug, *this, "Received EvtProfileClear");

        fsm.ClearProfile();

        fsm.SendLog(Log::LogLevel::Info, *this, "Program cleared, returning to PROFILE");
        return STATE_PROFILE;
    }

    etl::fsm_state_id_t ProfileLoadedState::on_event(EvtError const& anEvent)
    {
        get_fsm_context().SendLog(Log::LogLevel::Error, *this, "Received EvtError: {}", anEvent.msg);

        return STATE_ERROR;
    }

    etl::fsm_state_id_t ProfileLoadedState::on_event(EvtProfileSetNextSegment const& anEvent)
    {
        auto& fsm = get_fsm_context();
        if (!fsm.SetCurrentProfileCurrentSegment(anEvent.segmentIndex, anEvent.segmentTime))
        {
            fsm.SendLog(Log::LogLevel::Warn, *this, "Segment {} is outside the profile, ignored", anEvent.segmentIndex);
        }
        return No_State_Change;
    }

    etl::fsm_state_id_t ProfileLoadedState::on_event_unknown(etl::imessage const& aMsg)
    {
        get_fsm_context().SendLog(Log::LogLevel::Warn, *this, "Received unknown event with ID: {}", static_cast<int>(aMsg.get_message_id()));

        return No_State_Change;
    }

    StateName ProfileLoadedState::Name() const
    {
        return "ProfileLoadedState";
    }
} // namespace HeatTreatFurnace::FSM

