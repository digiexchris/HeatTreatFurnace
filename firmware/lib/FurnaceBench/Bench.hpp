#pragma once

#include "FurnaceBench/FurnaceModel.hpp"
#include "FurnaceBench/MainsWave.hpp"
#include "FurnaceBench/Max31855.hpp"
#include "FurnaceBench/Max31856.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace FurnaceBench
{
    /// What the controller did since the last update
    struct BenchInputs
    {
        Coils coils;
        WaveCounts wave; ///< Totals, not since the last update
        std::uint32_t watchdogPulses = 0U;
        std::uint32_t kilnReads = 0U;
        std::uint32_t caseReads = 0U;
    };

    /// The front panel's buttons and knob. True is a closed contact, which pulls its wire low
    struct PanelContacts
    {
        bool start = false;
        bool stop = false;
        bool knob = false;
        bool encoderA = false;
        bool encoderB = false;
    };

    /// One thermocouple chip, and what's connected to it
    struct ChipOutputs
    {
        SensorChip chip = SensorChip::Max31855;
        std::uint32_t frame = 0U; ///< What a MAX31855 sends. See EncodeMax31855
        Max31856Inputs inputs; ///< For a MAX31856
    };

    /// What the controller should see
    struct BenchOutputs
    {
        WaveSettings wave;
        ChipOutputs kilnChip;
        ChipOutputs caseChip;
        std::uint32_t mainsFrequency = 60U;
        bool isK1FeedbackClosed = false;
        bool isK2FeedbackClosed = false;
        bool isLidClosed = false;
        bool isWatchdogTripped = false;
        PanelContacts panel;
        bool isControllerOff = false; ///< Hold the controller in reset
    };

    struct ConsoleCommand
    {
        const char* name;
        const char* arguments;
        const char* help;
    };

    using Words = std::vector<std::string_view>;

    /// A furnace that a real controller is wired to, driven from a text console
    class Bench
    {
    public:
        Bench();

        BenchOutputs Update(Millis anElapsed, const BenchInputs& anInputs);

        /// Run a command such as {"kiln", "500"}. Returns the text to show. Mistakes start with "error: "
        std::string Execute(const Words& someWords);

        /// What happened since this was last called, one per line. Empty unless watching
        std::string TakeEvents();

        [[nodiscard]] static std::vector<ConsoleCommand> GetCommands();
        [[nodiscard]] const FurnaceModel& GetModel() const { return myModel; }

    private:
        static constexpr std::size_t SECONDS = 10U;

        enum class Watch : std::uint8_t
        {
            Off,
            On,
            All ///< Every switch of the SSR too
        };

        /// Counts over one second
        struct Tally
        {
            std::uint32_t samples = 0U;
            std::uint32_t ssrOn = 0U;
            std::uint32_t conducting = 0U;
            std::uint32_t switches = 0U;
            std::uint32_t pulses = 0U;
            std::uint32_t kilnReads = 0U;
            std::uint32_t caseReads = 0U;
        };

        void PrivCount(Millis anElapsed, const BenchInputs& anInputs);
        void PrivReport(std::string_view aText);
        void PrivReportChanges(Millis anElapsed, const BenchInputs& anInputs);
        void PrivReportSilence(Millis& aTime, Millis anElapsed, std::uint32_t aCount, std::string_view aName);
        void PrivReset();
        void PrivUpdateChips();
        [[nodiscard]] WaveSettings PrivGetWave() const;

        [[nodiscard]] std::string PrivStatus() const;
        std::string PrivKiln(const Words& someArguments);
        std::string PrivCase(std::string_view aValue);
        std::string PrivChip(const Words& someArguments);
        std::string PrivSensor(const Words& someArguments);
        std::string PrivFault(const Words& someArguments);
        std::string PrivSet(const Words& someArguments);
        std::string PrivButton(std::string_view aName);
        std::string PrivPanel(const Words& someArguments);
        [[nodiscard]] PanelContacts PrivMovePanel(Millis anElapsed);
        std::string PrivWatchdog(std::string_view aValue);
        std::string PrivWatch(std::string_view aValue);
        std::string PrivPower(std::string_view aValue);
        std::string PrivNormal();

        FurnaceModel myModel;
        std::array<Tally, SECONDS> myTallies{};
        std::string myEvents;
        WaveCounts myWave;
        Millis myTime{0};
        Millis myPulseTime{0}; ///< Since the last watchdog pulse
        Millis myKilnReadTime{0};
        Millis myCaseReadTime{0};
        Millis mySsrOffTime{0};
        Millis myResetTime{0}; ///< Left of a press of RESET
        PanelContacts myHeld; ///< Stuck buttons
        PanelContacts myPressed; ///< Buttons held for a moment
        Millis myPressTime{0}; ///< Left of that moment
        Millis myTurnTime{0}; ///< Left of turning the knob
        bool myIsTurningRight = false;
        Millis myWatchdogTimeout;
        double myMillivoltsPerAmp;
        double myMiddleVolts;
        Coils myCoils;
        std::uint32_t myLoadedMoves = 0U; ///< Of K1, while current was flowing
        ChipOutputs myKilnChip;
        ChipOutputs myCaseChip;
        Watch myWatch = Watch::Off;
        bool myWasK1Closed = false;
        bool myWasK2Closed = false;
        bool myWasLidClosed = true;
        bool myWasWatchdogTripped = false;
        bool myIsControllerOff = false;
    };
}
