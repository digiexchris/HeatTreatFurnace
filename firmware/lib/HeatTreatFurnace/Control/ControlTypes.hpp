#ifndef HEATTREATFURNACE_CONTROL_CONTROL_TYPES_HPP
#define HEATTREATFURNACE_CONTROL_CONTROL_TYPES_HPP

#include <chrono>
#include <cstdint>

namespace HeatTreatFurnace::Control
{
    using Millis = std::chrono::milliseconds;

    enum class State : std::uint8_t
    {
        Off,
        ProfileEmpty,
        ProfileReady,
        ProfileChecking,
        ProfileRunning,
        ProfileStopped,
        ProfileCompleted,
        ManualIdle,
        ManualChecking,
        ManualHolding,
        Fault
    };

    /// Values are bits in CommandSet
    enum class CommandId : std::uint32_t
    {
        None = 0x000U,
        Load = 0x001U,
        Clear = 0x002U,
        Start = 0x004U,
        SetTemp = 0x008U,
        Stop = 0x010U,
        Off = 0x020U,
        SelectProfile = 0x040U,
        SelectManual = 0x080U,
        ClearFault = 0x100U
    };

    using CommandSet = std::uint32_t;

    struct Command
    {
        std::uint32_t ticket = 0U; ///< Returned with the reply
        float targetTemp = 0.0F; ///< SetTemp only
        std::uint16_t segment = 0U; ///< Start only, 1-based. 0 means not given
        std::uint16_t minute = 0U; ///< Start only, counted from the start of the program. Ignored if a segment is given
        CommandId id = CommandId::None;
    };

    enum class Result : std::uint8_t
    {
        Accepted,
        NotAllowedNow,
        FaultActive,
        FaultCausePresent,
        SwitchedOffAtFurnace,
        InvalidProgram,
        InvalidPosition,
        TargetOutOfRange
    };

    struct Reply
    {
        std::uint32_t ticket = 0U;
        Result result = Result::Accepted;
    };

    /// Codes are saved in logs. Never renumber or reuse one
    enum class FaultCode : std::uint16_t
    {
        None = 0U,
        KilnTooHot = 101U,
        KilnTooCold = 102U,
        CaseTooHot = 103U,
        KilnNotHeating = 104U,
        KilnThermocouple = 201U,
        CaseThermocouple = 202U,
        KilnReadingStale = 203U,
        CaseReadingStale = 204U,
        SsrStuckOn = 301U,
        NoHeatingCurrent = 302U,
        CurrentTooHigh = 303U,
        K1NotBlocking = 304U,
        CurrentSensorZero = 305U,
        K1DidNotClose = 401U,
        K1DidNotOpen = 402U,
        K2DidNotOpen = 403U
    };

    struct Readings
    {
        Millis kilnAge{0};
        Millis caseAge{0};
        float kilnTemp = 0.0F;
        float caseTemp = 0.0F;
        float current = 0.0F;
        bool isKilnValid = false;
        bool isCaseValid = false;
        bool isK1Closed = false;
        bool isK2Closed = false;
    };

    /// What the control cycle wants the outputs to be
    struct PowerRequest
    {
        bool closeK1 = false;
        bool ssrOn = false;
    };

    [[nodiscard]] const char* ToText(Result aResult);
    [[nodiscard]] const char* ToText(FaultCode aCode);

    [[nodiscard]] constexpr CommandSet ToBit(CommandId anId)
    {
        return static_cast<CommandSet>(anId);
    }
}

#endif // HEATTREATFURNACE_CONTROL_CONTROL_TYPES_HPP
