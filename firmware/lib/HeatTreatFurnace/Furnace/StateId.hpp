#ifndef HEAT_TREAT_FURNACE_STATE_HPP
#define HEAT_TREAT_FURNACE_STATE_HPP

#include "etl/fsm.h"
#include "etl/string.h"

namespace HeatTreatFurnace::Furnace
{
    inline constexpr size_t MAX_STATE_ID_NAME_LENGTH = 24;

    using StateName = etl::string<MAX_STATE_ID_NAME_LENGTH>;

    enum class StateId : uint8_t
    {
        OFF,
        ERROR, //sub-state of OFF mode. Stores the error that sent us here.
        PROFILE,
        PROFILE_LOADED,
        PROFILE_RUNNING,
        PROFILE_COMPLETED,
        PROFILE_STOPPED,
        MANUAL,
        MANUAL_OFF,
        MANUAL_ON,
        NUM_STATES
    };

    inline constexpr etl::fsm_state_id_t STATE_OFF = static_cast<etl::fsm_state_id_t>(StateId::OFF);
    inline constexpr etl::fsm_state_id_t STATE_ERROR = static_cast<etl::fsm_state_id_t>(StateId::ERROR);
    inline constexpr etl::fsm_state_id_t STATE_PROFILE = static_cast<etl::fsm_state_id_t>(StateId::PROFILE);
    inline constexpr etl::fsm_state_id_t STATE_PROFILE_LOADED = static_cast<etl::fsm_state_id_t>(StateId::PROFILE_LOADED);
    inline constexpr etl::fsm_state_id_t STATE_PROFILE_RUNNING = static_cast<etl::fsm_state_id_t>(StateId::PROFILE_RUNNING);
    inline constexpr etl::fsm_state_id_t STATE_PROFILE_COMPLETED = static_cast<etl::fsm_state_id_t>(StateId::PROFILE_COMPLETED);
    inline constexpr etl::fsm_state_id_t STATE_PROFILE_STOPPED = static_cast<etl::fsm_state_id_t>(StateId::PROFILE_STOPPED);
    inline constexpr etl::fsm_state_id_t STATE_MANUAL = static_cast<etl::fsm_state_id_t>(StateId::MANUAL);
    inline constexpr etl::fsm_state_id_t STATE_MANUAL_OFF = static_cast<etl::fsm_state_id_t>(StateId::MANUAL_OFF);
    inline constexpr etl::fsm_state_id_t STATE_MANUAL_ON = static_cast<etl::fsm_state_id_t>(StateId::MANUAL_ON);

    class BaseState
    {
    public:
        virtual ~BaseState() = default;
        BaseState(const BaseState&) = delete;
        BaseState& operator=(const BaseState&) = delete;
        BaseState(BaseState&&) = delete;
        BaseState& operator=(BaseState&&) = delete;
        [[nodiscard]] virtual StateName Name() const = 0;

    protected:
        BaseState() = default;
    };
} //namespace HeatTreatFurnace::Furnace

#endif //HEAT_TREAT_FURNACE_STATE_HPP
