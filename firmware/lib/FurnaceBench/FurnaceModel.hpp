#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace FurnaceBench
{
    using Millis = std::chrono::milliseconds;

    /// The relay coils that the controller drives. It drives the SSR too, but that has its own timing
    struct Coils
    {
        bool k1 = false;
        bool k2Hold = false; ///< The fault trip relay is energised
    };

    /// Parts that can fail. Values are bits
    enum class Fault : std::uint32_t
    {
        SsrStuckOn = 0x0001U,
        SsrStuckOff = 0x0002U,
        K1StuckClosed = 0x0004U,
        K1StuckOpen = 0x0008U,
        K2StuckClosed = 0x0010U,
        K2StuckOpen = 0x0020U,
        ElementFailed = 0x0040U,
        KilnProbeOutOfPlace = 0x0080U,
        K1FeedbackBroken = 0x0100U, ///< A broken wire reads as open
        K2FeedbackBroken = 0x0200U,
        CurrentSensorDead = 0x0400U,
        LidSwitchChattering = 0x0800U,
        LidSwitchDisconnected = 0x1000U, ///< Reads as open
        LidContactsDisagree = 0x2000U ///< Reads as closed, while K1's coil stays cut
    };

    /// What the furnace is like. The first ones match SimulatedCondition in the web page's messages
    enum class Condition : std::uint8_t
    {
        RoomTemp, ///< Celsius
        LineVoltage, ///< Percent of normal
        ElementWear, ///< Percent less current than when new
        HeaterPower, ///< Percent of normal
        HeatCapacity, ///< Percent of normal
        SsrDelay, ///< Milliseconds, besides waiting for the mains to cross zero
        K1Delay,
        K2Delay,
        ElementAmps, ///< When new and cold
        Speed, ///< Heats and cools this many times faster. The controller's own time doesn't change
        MainsFrequency ///< Hz
    };

    struct ConditionLimits
    {
        const char* name;
        const char* help;
        double normal;
        double lowest;
        double highest;
    };

    inline constexpr std::array<ConditionLimits, 11> CONDITIONS{{
        {"room", "Room temperature in C", 20.0, -30.0, 60.0},
        {"voltage", "Line voltage, % of normal", 100.0, 50.0, 150.0},
        {"wear", "Element wear, % less current", 0.0, 0.0, 90.0},
        {"heater", "Heater power, % of normal", 100.0, 5.0, 500.0},
        {"heat-capacity", "Heat needed to warm up, % of normal", 100.0, 5.0, 1000.0},
        {"ssr-delay", "SSR switching time in ms", 0.0, 0.0, 1000.0},
        {"k1-delay", "K1 switching time in ms", 100.0, 0.0, 5000.0},
        {"k2-delay", "K2 switching time in ms", 50.0, 0.0, 5000.0},
        {"amps", "Element current when new and cold", 30.0, 0.0, 200.0},
        {"speed", "Heat and cool this many times faster", 1.0, 1.0, 100.0},
        {"mains", "Mains frequency in Hz", 60.0, 50.0, 60.0},
    }};

    /**
     * @brief The kiln, contactors, lid switch, K2's coil circuit, and the external watchdog
     *
     * Follows firmware/docs/control-architecture.md, section 3. Knows nothing about modes or targets.
     */
    class FurnaceModel
    {
    public:
        FurnaceModel();

        /// Move the contactors. Do this before working out the current, then heat with what got through
        void Switch(Millis anElapsed, const Coils& someCoils);
        /// @param aShare The part of the time that current flowed, from 0 to 1
        void Heat(Millis anElapsed, double aShare);

        void PulseWatchdog();
        /// None means there's no external watchdog
        void SetWatchdogTimeout(std::optional<Millis> aTimeout);

        /// ON closes K2 only if everything else in its coil circuit is closed. It's held for a moment, as by a finger, so K2
        /// also closes if the controller only allows it just afterwards
        void PressOn();
        void PressOff();
        /// The RESET button, or a power cut to the controller. Clears the watchdog latch and drops K2
        void Reset();

        void SetEstop(bool anIsPressed) { myIsEstopPressed = anIsPressed; }
        void SetCaseSwitch(bool anIsOpen) { myIsCaseSwitchOpen = anIsOpen; }
        void SetLid(bool anIsOpen) { myIsLidOpen = anIsOpen; }
        void SetFault(Fault aFault, bool anIsActive);
        void ClearFaults() { myFaults = 0U; }
        [[nodiscard]] bool Has(Fault aFault) const;

        /// Limits the value to the condition's range, and ignores one that isn't a number
        void SetCondition(Condition aCondition, double aValue);
        [[nodiscard]] double GetCondition(Condition aCondition) const;
        [[nodiscard]] Millis GetDelay(Condition aCondition) const;

        /// Change the temperature, then let it heat and cool as usual
        void SetKilnTemp(double aTemp);
        /// Keep the temperature fixed whatever the heater does. None goes back to normal
        void HoldKilnTemp(std::optional<double> aTemp);
        void HoldCaseTemp(std::optional<double> aTemp);

        [[nodiscard]] double GetKilnTemp() const { return myKilnTemp; }
        /// What the thermocouple measures, which differs if it's out of place
        [[nodiscard]] double GetKilnProbeTemp() const { return myProbeTemp; }
        [[nodiscard]] double GetCaseTemp() const;
        /// The thermocouple chips' own temperature
        [[nodiscard]] double GetBoardTemp() const;

        [[nodiscard]] bool IsK1Closed() const { return myIsK1Closed; }
        [[nodiscard]] bool IsK2Closed() const { return myIsK2Closed; }
        [[nodiscard]] bool IsK1FeedbackClosed() const { return myIsK1Closed && !Has(Fault::K1FeedbackBroken); }
        [[nodiscard]] bool IsK2FeedbackClosed() const { return myIsK2Closed && !Has(Fault::K2FeedbackBroken); }
        [[nodiscard]] bool IsLidOpen() const { return myIsLidOpen; }
        /// What the controller's lid input reads
        [[nodiscard]] bool IsLidFeedbackClosed() const { return myIsLidFeedbackClosed; }
        [[nodiscard]] bool IsWatchdogTripped() const { return myIsWatchdogTripped; }
        [[nodiscard]] bool HasWatchdog() const { return myWatchdogTimeout.has_value(); }
        [[nodiscard]] bool IsEstopPressed() const { return myIsEstopPressed; }
        [[nodiscard]] bool IsCaseSwitchOpen() const { return myIsCaseSwitchOpen; }
        [[nodiscard]] bool IsKilnHeld() const { return myHeldKilnTemp.has_value(); }
        [[nodiscard]] bool IsCaseHeld() const { return myHeldCaseTemp.has_value(); }

        /// Current would flow if the SSR were on
        [[nodiscard]] bool CanConduct() const;
        /// RMS amps while current flows, at the present temperature
        [[nodiscard]] double GetElementCurrent() const;

    private:
        [[nodiscard]] bool PrivIsK2CircuitClosed() const;

        std::array<double, CONDITIONS.size()> myConditions{};
        std::optional<double> myHeldKilnTemp;
        std::optional<double> myHeldCaseTemp;
        std::optional<Millis> myWatchdogTimeout;
        double myKilnTemp;
        double myProbeTemp;
        Millis myTime{0};
        Millis myK1Time{0}; ///< Since each coil was switched
        Millis myK2Time{0};
        Millis myWatchdogTime{0}; ///< Since the last pulse
        std::uint32_t myFaults = 0U;
        bool myK2Hold = false;
        bool myK1Coil = false; ///< Commanded on, with the lid switch's contact closed
        bool myK2Latched = false; ///< By ON, until its circuit breaks
        Millis myOnPress{0}; ///< How much longer ON is held
        bool myK2Coil = false;
        bool myIsK1Closed = false;
        bool myIsK2Closed = false;
        bool myIsLidFeedbackClosed = true;
        bool myIsWatchdogTripped = false;
        bool myIsLidOpen = false;
        bool myIsEstopPressed = false;
        bool myIsCaseSwitchOpen = false;
    };
}
