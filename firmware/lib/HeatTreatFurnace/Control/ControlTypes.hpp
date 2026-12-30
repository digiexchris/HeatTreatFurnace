#ifndef HEATTREATFURNACE_CONTROL_CONTROL_TYPES_HPP
#define HEATTREATFURNACE_CONTROL_CONTROL_TYPES_HPP

#include <etl/array.h>

#include <chrono>
#include <cstdint>
#include <limits>

namespace HeatTreatFurnace::Control
{
    using Millis = std::chrono::milliseconds;
    using Micros = std::chrono::microseconds;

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
    enum class CommandId : std::uint16_t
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
        Jump = 0x800U,
        LearnCurrent = 0x1000U ///< New elements were fitted, so forget the old ones' current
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
        CurrentSensor = 305U,
        K1DidNotClose = 401U,
        K1DidNotOpen = 402U,
        K2DidNotOpen = 403U,
        SavedDataDamaged = 501U,
        StartButtonStuck = 601U,
        StopButtonStuck = 602U,
        KnobStuck = 603U
    };

    struct Reply
    {
        std::uint32_t ticket = 0U;
        Result result = Result::Accepted;
        FaultCode cause = FaultCode::None; ///< FaultCausePresent only: what is still wrong
    };

    enum class SsrMode : std::uint8_t
    {
        Off,
        On,
        Regulate ///< On for a share of each window
    };

    /// What the SSR's timer should do until the next command
    struct SsrCommand
    {
        static constexpr std::int32_t FULL_POWER = 10000;

        Micros mainsCycle{16667}; ///< Length of one cycle of the mains supply
        Millis window{100};
        Millis switchTime{20}; ///< Longest time the SSR takes to switch
        Millis permission{1000}; ///< Without a new command for this long, the SSR switches off
        std::int32_t power = 0; ///< Out of FULL_POWER. A new one applies from the next window
        SsrMode mode = SsrMode::Off;
    };

    /// What the SSR has done since startup. Compare two of them to see what happened in between
    struct SsrStatus
    {
        Micros onTime{0};
        Micros windowsTime{0}; ///< Length of all finished windows
        Micros windowsOnTime{0}; ///< onTime at the end of the last one
        std::uint32_t windows = 0U;
        std::uint32_t switches = 0U; ///< Times it has been switched on or off
        std::uint32_t onChecks = 0U; ///< Measurements taken while on
        std::uint32_t offChecks = 0U;
        float onCurrent = 0.0F; ///< The last of each, in amps. Uncalibrated from the driver, like Readings::current
        float offCurrent = 0.0F;
        bool isOn = false; ///< What it's told to be now
    };

    /// Why a thermocouple can't be read. Saved with a fault, so never renumber or reuse one
    enum class SensorError : std::uint8_t
    {
        None = 0U, ///< Also if the reason isn't known
        OpenCircuit = 1U,
        ShortToGround = 2U,
        ShortToSupply = 3U
    };

    /// The front panel's button that was already closed at startup and hasn't opened since
    enum class StuckButton : std::uint8_t
    {
        None,
        Start,
        Stop,
        Knob
    };

    struct Readings
    {
        Millis kilnAge{0}; ///< Time since kilnTemp was last read without an error
        Millis caseAge{0};
        float kilnTemp = 0.0F; ///< The last good reading. Drivers must not replace it with a bad one
        float caseTemp = 0.0F;
        float boardTemp = 0.0F; ///< The circuit board's, from the kiln thermocouple chip's own sensor. Only shown
        float current = 0.0F; ///< Amps over the last 2 mains cycles. Drivers give it uncalibrated; ControlLoop calibrates it
        float peakCurrent = 0.0F; ///< The same, but the highest since the last Read
        Micros mainsCycle{0}; ///< Measured from the current, or 0 if none has flowed yet
        SsrStatus ssr;
        bool isKilnValid = false; ///< False if the latest attempt to read it failed
        bool isCaseValid = false;
        SensorError kilnError = SensorError::None; ///< Of the latest attempt to read it
        SensorError caseError = SensorError::None;
        bool isK1Closed = false;
        bool isK2Closed = false;
        bool isLidClosed = false;
        bool isCurrentValid = true; ///< False if the current sensor's signal is missing, or doesn't rest near its middle
        StuckButton stuckButton = StuckButton::None; ///< From PanelInput
    };

    /// What the control cycle wants the outputs to be
    struct PowerRequest
    {
        bool closeK1 = false;
        SsrCommand ssr;
    };

    /// The heating over one or more whole windows, for the web page
    struct SsrReport
    {
        std::uint32_t number = 0U; ///< Changes with each new one. 0 if there isn't one yet
        Micros time{0};
        Micros onTime{0};
        float current = 0.0F; ///< Amps while on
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
        double charge = 0.0; ///< Element current over time, in amp-seconds. The time on x the last current measured while on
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
        float normalCurrent = 0.0F; ///< Element current when it was calibrated, or 0 after new elements were fitted
        bool isCalibrated = false;
    };

    /// The element current while the kiln is within one 50 °C band, in amps, or 0 if it isn't known yet
    struct ElementBand
    {
        float current = 0.0F; ///< Follows the elements as they age
        float reference = 0.0F; ///< When the elements were first measured, after calibrating
    };

    inline constexpr std::uint32_t ELEMENT_BAND_COUNT = 28U; ///< Up to 1400 °C
    using ElementBands = etl::array<ElementBand, ELEMENT_BAND_COUNT>;

    /// From a backup
    struct Measurements
    {
        Calibration calibration;
        ElementBands bands{};
    };

    struct ElementReport
    {
        ElementBands bands{};
        std::uint32_t changeNumber = 0U; ///< Changes when the bands do, apart from small differences during a run
        std::uint32_t restartNumber = 0U; ///< Changes when the elements are learned again from the beginning
        std::uint32_t runNumber = 0U; ///< Changes with each new runDrift
        float runDrift = 0.0F; ///< Of the last run that covered enough bands: -0.1 is 10% less current than the reference
        float ageing = 0.0F; ///< The same, averaged over the latest runs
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
    /// These say "furnace", which AppendFor replaces with the user's equipment type
    [[nodiscard]] const char* ToText(FaultCode aCode);
    /// Empty if there is no more to say
    [[nodiscard]] const char* ToText(SensorError anError);

    /// The next number for a counter, skipping 0 when it wraps around
    [[nodiscard]] constexpr std::uint32_t NextCount(std::uint32_t aCount)
    {
        return (aCount < std::numeric_limits<std::uint32_t>::max()) ? (aCount + 1U) : 1U;
    }

    [[nodiscard]] constexpr CommandSet ToBit(CommandId anId)
    {
        return static_cast<CommandSet>(anId);
    }
}

#endif // HEATTREATFURNACE_CONTROL_CONTROL_TYPES_HPP
