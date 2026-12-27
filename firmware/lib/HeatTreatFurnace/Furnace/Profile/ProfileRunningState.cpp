//
// Created by chris on 12/14/25.
//

#include "ProfileRunningState.hpp"

#include "Furnace/StateId.hpp"
#include "Furnace/Events.hpp"
#include "Furnace/FurnaceFsm.hpp"
#include "Log/LogLevel.hpp"

namespace HeatTreatFurnace::Furnace
{
    etl::fsm_state_id_t ProfileRunningState::on_enter_state()
    {
        FurnaceFsm& fsm = get_fsm_context();

        if (!fsm.IsProfileSet())
        {
            //Transition immediately to Profile with no loaded profile.
            const EvtModeProfile evt;
            fsm.PostInternal(evt);
        }
        else
        {
            auto res = fsm.UpdateNextProfileTempTarget();
            if (res == FurnaceFsm::ProfileUpdateResult::END)
            {
                fsm.HandleProfileCompleted(res, *this);
            }
            else
            {
                fsm.SetHeaterOn();
            }
        }

        return No_State_Change;
    }

    void ProfileRunningState::on_exit_state()
    {
        auto& fsm = get_fsm_context();
        fsm.SetHeaterOff();
    }

    etl::fsm_state_id_t ProfileRunningState::on_event(EvtModeOff const&)
    {
        return STATE_OFF;
    }

    etl::fsm_state_id_t ProfileRunningState::on_event(EvtModeManual const&)
    {
        return STATE_MANUAL;
    }

    etl::fsm_state_id_t ProfileRunningState::on_event(EvtProfileStop const&)
    {
        //The exit state takes care of the heater, so we just need to transition.
        return STATE_PROFILE_STOPPED;
    }

    etl::fsm_state_id_t ProfileRunningState::on_event(EvtProfileComplete const&)
    {
        auto& fsm = get_fsm_context();
        fsm.SetProfileCompleted();
        return STATE_PROFILE_COMPLETED;
    }

    etl::fsm_state_id_t ProfileRunningState::on_event(EvtProfileSetNextSegment const& anEvent)
    {
        auto& fsm = get_fsm_context();
        if (!fsm.SetCurrentProfileCurrentSegment(anEvent.segmentIndex, anEvent.segmentTime))
        {
            fsm.SendLog(Log::LogLevel::Warn, *this, "Segment {} is outside the profile, ignored", anEvent.segmentIndex);
        }
        return No_State_Change;
    }

    etl::fsm_state_id_t ProfileRunningState::on_event(EvtTick const&)
    {
        auto& fsm = get_fsm_context();
        auto result = fsm.UpdateNextProfileTempTarget();
        fsm.HandleProfileCompleted(result, *this);
        return No_State_Change;
    }

    etl::fsm_state_id_t ProfileRunningState::on_event(EvtError const&)
    {
        //unconditionally transition to error
        return STATE_ERROR;
    }

    etl::fsm_state_id_t ProfileRunningState::on_event_unknown(etl::imessage const&)
    {
        auto& fsm = get_fsm_context();
        fsm.SendLog(Log::LogLevel::Debug, *this, "Unknown event received, stopping profile");
        return STATE_ERROR;
    }

    StateName ProfileRunningState::Name() const
    {
        return "Profile::ProfileRunningState";
    }
}
