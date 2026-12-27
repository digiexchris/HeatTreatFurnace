#ifndef HEATTREATFURNACE_FURNACE_EVENTS_HPP
#define HEATTREATFURNACE_FURNACE_EVENTS_HPP

#include "Furnace/Types.hpp"

#include <etl/message.h>
#include <etl/string.h>
#include <etl/fsm.h>

#include "StateId.hpp"
#include "Profile/Profile.hpp"

namespace HeatTreatFurnace::Furnace
{
    class FurnaceFsm;
    /**
     * @brief Event message IDs for ETL message routing
     */
    enum class EventId : etl::message_id_t
    {
        EVENT_MODE_OFF = 0,
        EVENT_MODE_PROFILE,
        EVENT_MODE_MANUAL,
        EVENT_PROFILE_LOAD,
        EVENT_PROFILE_ALREADY_LOADED,
        EVENT_PROFILE_START,
        EVENT_PROFILE_SET_NEXT_SEGMENT, //Sets the next segment to execute, for instance to skip to a point in the program instead of starting at the beginning
        EVENT_PROFILE_STOP,
        EVENT_PROFILE_CLEAR,
        EVENT_PROFILE_COMPLETE,
        EVENT_MANUAL_SET_TEMP,
        EVENT_MANUAL_SET_ON,
        EVENT_MANUAL_SET_OFF,
        EVENT_TICK,
        EVENT_ERROR,
        NUM_EVENTS
    };

    using enum EventId;

    inline etl::string<32> EventIdToString(EventId anEvtId)
    {
        etl::string<32> name;

        switch (anEvtId)
        {
        case EVENT_MODE_OFF:
            name = "EVENT_MODE_OFF";
            break;
        case EVENT_MODE_PROFILE:
            name = "EVENT_MODE_PROFILE";
            break;
        case EVENT_MODE_MANUAL:
            name = "EVENT_MODE_MANUAL";
            break;
        case EVENT_PROFILE_LOAD:
            name = "EVENT_PROFILE_LOAD";
            break;
        case EVENT_PROFILE_ALREADY_LOADED:
            name = "EVENT_PROFILE_ALREADY_LOADED";
            break;
        case EVENT_PROFILE_START:
            name = "EVENT_PROFILE_START";
            break;
        case EVENT_PROFILE_SET_NEXT_SEGMENT:
            name = "EVENT_PROFILE_SET_NEXT_SEGMENT";
            break;
        case EVENT_PROFILE_STOP:
            name = "EVENT_PROFILE_STOP";
            break;
        case EVENT_PROFILE_CLEAR:
            name = "EVENT_PROFILE_CLEAR";
            break;
        case EVENT_PROFILE_COMPLETE:
            name = "EVENT_PROFILE_COMPLETE";
            break;
        case EVENT_MANUAL_SET_TEMP:
            name = "EVENT_MANUAL_SET_TEMP";
            break;
        case EVENT_MANUAL_SET_ON:
            name = "EVENT_MANUAL_SET_ON";
            break;
        case EVENT_MANUAL_SET_OFF:
            name = "EVENT_MANUAL_SET_OFF";
            break;
        case EVENT_TICK:
            name = "EVENT_TICK";
            break;
        case EVENT_ERROR:
            name = "EVENT_ERROR";
            break;
        case NUM_EVENTS:
            name = "NUM_EVENTS";
            break;
        default:
            name = "UNKNOWN_EVENT";
            break;
        }

        return name;
    }

    template <EventId E>
    struct EvtBase : public etl::message<static_cast<etl::message_id_t>(E)>
    {
        EvtBase() : etl::message<static_cast<etl::message_id_t>(E)>()
        {
        }
    };

    /// Event to switch furnace to OFF mode, turn off the emergency relay, turn off the heaters.
    struct EvtModeOff : public EvtBase<EVENT_MODE_OFF>
    {
        EvtModeOff() : EvtBase()
        {
        }
    };

    /// Event to switch furnace to PROFILE mode, auto transition to LOADED if a program was already loaded.
    struct EvtModeProfile : public EvtBase<EVENT_MODE_PROFILE>
    {
        EvtModeProfile() : EvtBase()
        {
        }
    };

    /// Transitions to MANUAL using the current target. turns the heater on if off.
    struct EvtModeManual : public EvtBase<EVENT_MODE_MANUAL>
    {
        EvtModeManual() : EvtBase()
        {
        }
    };

    /**
     * @brief Event to load a profile into the FSM
     *
     * Can be sent from any main mode, and non-running profile states.
     * It will only cause a state change if in the PROGRAM state other than LOADED.
     */
    struct EvtProfileLoad : public EvtBase<EVENT_PROFILE_LOAD>
    {
        Profile profile;

        explicit EvtProfileLoad(Profile const& aProfile) : EvtBase(), profile(aProfile)
        {
        }
    };

    struct EvtProfileComplete : public EvtBase<EVENT_PROFILE_COMPLETE>
    {
        EvtProfileComplete() : EvtBase()
        {
        }
    };

    //Simple transition to Loaded from Profile root state
    struct EvtProfileAlreadyLoaded : public EvtBase<EVENT_PROFILE_ALREADY_LOADED>
    {
        EvtProfileAlreadyLoaded() : EvtBase()
        {
        }
    };

    /// Event to start program execution from PROFILE, PROFILE_LOADED, PROFILE_STOPPED, PROFILE_COMPLETED state
    /// Continues profile if it was stopped in-progress (ie. paused)
    struct EvtProfileStart : public EvtBase<EVENT_PROFILE_START>
    {
        EvtProfileStart() : EvtBase()
        {
        }
    };

    /// Event to set the next segment to execute in the profile
    /// in the completed state, transition to Loaded again.
    struct EvtProfileSetNextSegment : public EvtBase<EVENT_PROFILE_SET_NEXT_SEGMENT>
    {
        uint16_t segmentIndex;
        std::chrono::seconds segmentTime;

        explicit EvtProfileSetNextSegment(uint16_t aSegmentIndex, std::chrono::seconds aSegmentTime = std::chrono::seconds(0))
            : EvtBase(), segmentIndex(aSegmentIndex), segmentTime(aSegmentTime)
        {
        }
    };

    /// Stop the profile, hold the current temp target. ie. pause, or stop to switch to manual mode.
    /// If the user then switches to OFF, then the heater shuts off.
    struct EvtProfileStop : public EvtBase<EVENT_PROFILE_STOP>
    {
        EvtProfileStop() : EvtBase()
        {
        }
    };

    /// Event to clear the loaded program and return to the previous state if not in a PROFILE state
    /// If in a PROFILE sub-state, switch to PROFILE.
    struct EvtProfileClear : public EvtBase<EVENT_PROFILE_CLEAR>
    {
        EvtProfileClear() : EvtBase()
        {
        }
    };

    /**
     * @brief Event indicating an error condition
     *
     * Routes the FSM to ERROR state with error details for logging and UI use.
     * When posted, flushes the queue and delivers directly to the FSM.
     */
    struct EvtError : public EvtBase<EVENT_ERROR>
    {
        Error error;
        Domain domain;
        etl::string<96> msg;

        EvtError(Error anError, Domain aDomain, etl::string<1024> const& aMessage)
            : EvtBase(), error(anError), domain(aDomain), msg(aMessage)
        {
        }
    };

    /**
     * @brief Event to set manual temperature control
     *
     * Transitions to MANUAL, and emits EVENT_HEATER_SET_TARGET, and EVENT_HEATER_ON.
     */
    struct EvtManualSetTemp : public EvtBase<EVENT_MANUAL_SET_TEMP>
    {
        float targetTemp;

        explicit EvtManualSetTemp(float aTargetTemp) : EvtBase(), targetTemp(aTargetTemp)
        {
        }
    };

    struct EvtManualSetOn : public EvtBase<EVENT_MANUAL_SET_ON>
    {
        EvtManualSetOn() : EvtBase()
        {
        }
    };

    struct EvtManualSetOff : public EvtBase<EVENT_MANUAL_SET_OFF>
    {
        EvtManualSetOff() : EvtBase()
        {
        }
    };

    /// Event for periodic system tick updates
    /// currently used in the PROGRAM_RUNNING state to time when to do another
    /// update to move to the next temp target.
    struct EvtTick : public EvtBase<EVENT_TICK>
    {
        EvtTick() : EvtBase()
        {
        }
    };
} // namespace HeatTreatFurnace::FSM

#endif // HEATTREATFURNACE_FURNACE_EVENTS_HPP
