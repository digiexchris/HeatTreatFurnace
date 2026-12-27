// SPDX-License-Identifier: MIT
// Copyright (c) 2025 Chris Sutton

/**
 * @file Types.hpp
 * @brief Common type definitions for the FSM implementation
 *
 * This file defines error codes and domain identifiers used throughout the FSM.
 * These types are used for error handling, logging, and event routing.
 */

#ifndef HEATTREATFURNACE_FURNACE_TYPES_HPP
#define HEATTREATFURNACE_FURNACE_TYPES_HPP

#include <cstdint>

namespace HeatTreatFurnace::Furnace
{
    /// Maximum size in bytes for any event message stored in the queue
    inline constexpr std::size_t MaxMessageSize = 128U;

    /**
     * @brief Error codes for FSM error handling
     *
     * Used in EvtError events to indicate the type of error that occurred.
     */
    enum class Error : uint8_t
    {
        Unknown,
        SafetyInterlock,
        SensorFailure,
        ControllerFailure,
        ProfileInvalid,
        TemperatureOutOfBounds,
        EventQueueOverflow
    };

    /**
     * @brief Domain indicating the origin of an error or event
     *
     * Used to categorize events by their source subsystem for logging and routing.
     */
    enum class Domain : uint8_t
    {
        UI,
        Furnace,
        StateMachine
    };
} // namespace HeatTreatFurnace::FSM

#endif // HEATTREATFURNACE_FURNACE_TYPES_HPP
