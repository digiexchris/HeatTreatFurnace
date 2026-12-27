#include "ErrorState.hpp"
#include "Furnace/StateId.hpp"
#include "Furnace/Events.hpp"
#include "Log/LogService.hpp"

#include <etl/fsm.h>

#include "Furnace/FurnaceFsm.hpp"

namespace HeatTreatFurnace::Furnace
{
    etl::fsm_state_id_t ErrorState::on_enter_state()
    {
        get_fsm_context().SendLog(Log::LogLevel::Error, *this, "Entered ERROR state");
        return No_State_Change;
    }

    void ErrorState::on_exit_state()
    {
        get_fsm_context().SendLog(Log::LogLevel::Info, *this, "Exiting ERROR state");
    }

    etl::fsm_state_id_t ErrorState::on_event(EvtModeOff const&)
    {
        return STATE_OFF;
    }

    etl::fsm_state_id_t ErrorState::on_event(EvtModeManual const&)
    {
        return STATE_MANUAL;
    }

    etl::fsm_state_id_t ErrorState::on_event(EvtModeProfile const&)
    {
        return STATE_PROFILE;
    }

    etl::fsm_state_id_t ErrorState::on_event(EvtTick const&)
    {
        return No_State_Change;
    }

    etl::fsm_state_id_t ErrorState::on_event(EvtError const& anEvent)
    {
        get_fsm_context().SendLog(Log::LogLevel::Error, *this, "Received additional EvtError: {}", anEvent.msg);

        // TODO: Log additional error
        // TODO: May need to escalate error severity

        return No_State_Change;
    }

    etl::fsm_state_id_t ErrorState::on_event_unknown(etl::imessage const& aMsg)
    {
        get_fsm_context().SendLog(Log::LogLevel::Warn, *this, "Received unknown event with ID: {}", static_cast<int>(aMsg.get_message_id()));
        return No_State_Change;
    }

    StateName ErrorState::Name() const
    {
        return "ErrorState";
    }
} // namespace HeatTreatFurnace::FSM

