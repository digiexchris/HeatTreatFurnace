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
        ProfilePaused, ///< The lid is open. Carries on when it closes
        ProfileStopped,
        ProfileCompleted,
        ManualIdle,
        ManualChecking,
        ManualHolding,
        ManualPaused,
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
        ClearFault = 0x100U,
        CalibrateCurrent = 0x200U,
        Configure = 0x400U,
        Jump = 0x800U
    };

    using CommandSet = std::uint32_t;

    struct Command
    {
        std::uint32_t ticket = 0U; ///< Returned with the reply
        float targetTemp = 0.0F; ///< SetTemp only
        float current = 0.0F; ///< CalibrateCurrent only: the clamp meter reading, in amps
        std::uint32_t seconds = 0U; ///< Jump only, counted from the start of the profile
        CommandId id = CommandId::None;
    };

    enum class Result : std::uint8_t
    {
        Accepted,
        NotAllowedNow,
        FaultActive,
        FaultCausePresent,
        SwitchedOffAtFurnace,
        LidOpen,
        InvalidProfile,
        InvalidPosition,
        TargetOutOfRange,
        CalibrationNotReady,
        CalibrationImplausible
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
        K2DidNotOpen = 403U,
        SavedDataDamaged = 501U
    };

    struct Readings
    {
        Millis kilnAge{0}; ///< Time since kilnTemp was last read without an error
        Millis caseAge{0};
        float kilnTemp = 0.0F; ///< The last good reading. Drivers must not replace it with a bad one
        float caseTemp = 0.0F;
        float current = 0.0F; ///< Amps. Drivers give it uncalibrated; ControlLoop calibrates it
        bool isKilnValid = false; ///< False if the latest attempt to read it failed
        bool isCaseValid = false;
        bool isK1Closed = false;
        bool isK2Closed = false;
        bool isLidClosed = false;
    };

    /// What the control cycle wants the outputs to be
    struct PowerRequest
    {
        bool closeK1 = false;
        bool ssrOn = false;
    };

    /// What current to expect, in amps
    struct CurrentLimits
    {
        float maxOff = 0.0F; ///< Anything above this counts as current while the power is off
        float minOn = 0.0F;
        float maxOn = 0.0F;
    };

    /// Added up every cycle since startup. Compare two of them to get averages
    struct Totals
    {
        Millis time{0};
        double charge = 0.0; ///< Element current over time, in amp-seconds
        double power = 0.0; ///< Percent-seconds
    };

    /// How far a run has got. Saved so that it can be resumed after a restart
    struct RunPlace
    {
        double charge = 0.0; ///< Amp-seconds used by the run so far
        Millis elapsed{0}; ///< Time into the segment
        Millis runTime{0}; ///< Real time from the run's first start to now, or to when it stopped
        Millis waitTime{0}; ///< The part of it spent waiting for the kiln
        Millis stoppedTime{0}; ///< Since it stopped, or 0
        std::uint16_t segment = 0U; ///< Counted from 0
        bool isInProgress = false;
        bool isMoved = false; ///< The place was moved after the run stopped
        bool isEnded = false; ///< Stopped for so long that Start begins a new run
    };

    struct Calibration
    {
        float zero = 0.0F; ///< Sensor reading with no current
        float factor = 1.0F;
        float normalCurrent = 0.0F; ///< Element current when it was calibrated
        bool isCalibrated = false;
    };

    /// What was happening when a fault tripped
    struct FaultRecord
    {
        Readings readings;
        float targetTemp = 0.0F; ///< 0 if there was none
        std::int64_t timeMs = 0; ///< Since 1970, or 0 if unknown. Filled in when it's saved
        std::uint16_t segment = 0U; ///< 1-based, 0 if no run was in progress
        std::uint8_t selfTestStep = 0U; ///< 1 to 4, as numbered in control-architecture.md, or 0
        FaultCode code = FaultCode::None;
        State state = State::Off;
        PowerRequest outputs; ///< Commanded just before the trip
    };

    /// Kept through a reboot
    struct SavedSafety
    {
        FaultRecord fault; ///< The code is None if no fault was active
        Calibration calibration;
    };

    [[nodiscard]] const char* ToText(State aState);
    [[nodiscard]] const char* ToText(Result aResult);
    [[nodiscard]] const char* ToText(FaultCode aCode);

    [[nodiscard]] constexpr CommandSet ToBit(CommandId anId)
    {
        return static_cast<CommandSet>(anId);
    }
}

#endif // HEATTREATFURNACE_CONTROL_CONTROL_TYPES_HPP
