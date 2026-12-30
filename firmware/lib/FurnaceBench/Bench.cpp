#include "FurnaceBench/Bench.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <optional>

namespace FurnaceBench
{
    namespace
    {
        constexpr Millis WATCHDOG_TIMEOUT{7800}; // TPS3431 with 100 nF
        constexpr Millis RESET_PRESS{300};
        constexpr Millis PANEL_PRESS{100};
        constexpr Millis QUARTER_CLICK{10};
        constexpr Millis CLICK_TIME{100}; // Slow enough not to count as turning quickly
        constexpr Millis SILENCE{1000};
        constexpr std::size_t MAX_EVENTS = 4096U; // Characters waiting to be shown
        constexpr Millis IDLE{2000}; // Longer than the gaps in most SSR windows
        // An 18 ohm burden on a 1000:1 current transformer. Placeholders until the real one is chosen
        constexpr double MILLIVOLTS_PER_AMP = 18.0;
        constexpr double MIDDLE_VOLTS = 1.65;
        constexpr double SUPPLY_VOLTS = 3.3; // The highest output

        struct NamedFault
        {
            std::string_view name;
            Fault fault;
        };

        constexpr std::array<NamedFault, 14> FAULTS{{
            {"ssr-stuck-on", Fault::SsrStuckOn},
            {"ssr-stuck-off", Fault::SsrStuckOff},
            {"k1-stuck-closed", Fault::K1StuckClosed},
            {"k1-stuck-open", Fault::K1StuckOpen},
            {"k2-stuck-closed", Fault::K2StuckClosed},
            {"k2-stuck-open", Fault::K2StuckOpen},
            {"element", Fault::ElementFailed},
            {"probe-out-of-place", Fault::KilnProbeOutOfPlace},
            {"k1-feedback", Fault::K1FeedbackBroken},
            {"k2-feedback", Fault::K2FeedbackBroken},
            {"current-sensor", Fault::CurrentSensorDead},
            {"lid-chatter", Fault::LidSwitchChattering},
            {"lid-wire", Fault::LidSwitchDisconnected},
            {"lid-contacts", Fault::LidContactsDisagree},
        }};

        struct NamedChipState
        {
            std::string_view name;
            ChipState state;
        };

        constexpr std::array<NamedChipState, 6> CHIP_STATES{{
            {"ok", ChipState::Ok},
            {"open", ChipState::Open},
            {"gnd", ChipState::ShortToGround},
            {"vcc", ChipState::ShortToSupply},
            {"dead", ChipState::Dead},
            {"missing", ChipState::Missing},
        }};

        struct NamedChip
        {
            std::string_view name;
            SensorChip chip;
        };

        constexpr std::array<NamedChip, 2> CHIPS{{
            {"max31855", SensorChip::Max31855},
            {"max31856", SensorChip::Max31856},
        }};

        struct NamedType
        {
            std::string_view name;
            ThermocoupleType type;
        };

        constexpr std::array<NamedType, 8> TYPES{{
            {"k", ThermocoupleType::K},
            {"j", ThermocoupleType::J},
            {"n", ThermocoupleType::N},
            {"r", ThermocoupleType::R},
            {"s", ThermocoupleType::S},
            {"t", ThermocoupleType::T},
            {"e", ThermocoupleType::E},
            {"b", ThermocoupleType::B},
        }};

        constexpr std::array<ConsoleCommand, 16> COMMANDS{{
            {"status", "", "Show what the controller is doing and what it's being told"},
            {"watch", "on|all|off", "Show every change as it happens. All adds each switch of the SSR"},
            {"kiln", "<C> | hold <C> | auto", "Set the kiln temperature; hold keeps it there whatever the heater does"},
            {"case", "<C> | auto", "Hold the case at a temperature, or let it follow the kiln"},
            {"set", "<name> <value>", "Change what the furnace is like. On its own, lists the names and values"},
            {"chip", "kiln|case max31855|max31856 [k|j|n|r|s|t|e|b]", "Fit another thermocouple chip and thermocouple. Type K unless you say"},
            {"sensor", "kiln|case ok|open|gnd|vcc|dead|missing|dip", "Break a thermocouple or its chip. Dip makes a MAX31856 lose its settings"},
            {"fault", "<name> on|off", "Break a part. On its own, lists the parts"},
            {"lid", "open|closed", "Open or close the lid"},
            {"button", "on|off|reset", "Press a button on the furnace"},
            {"panel", "start|stop|press [hold|release] | left|right [clicks]", "Use the front panel. Hold keeps a button stuck until release"},
            {"estop", "pressed|released", "Emergency stop"},
            {"thermal", "open|closed", "Case thermal switch"},
            {"watchdog", "on|off|<seconds>", "External watchdog. Switch it off while stopped in a debugger"},
            {"power", "on|off", "Cut the controller's power, by holding it in reset. K2 drops too"},
            {"normal", "", "Undo every fault, setting, and held temperature. Leaves the kiln temperature as it is"},
        }};

        /// The entry whose member has this value, or the end
        template <typename Entry, std::size_t SIZE, typename Member, typename Value>
        const Entry* Find(const std::array<Entry, SIZE>& someEntries, const Value& aValue, Member Entry::* aMember)
        {
            return std::find_if(someEntries.begin(), someEntries.end(), [&](const Entry& anEntry) { return anEntry.*aMember == aValue; });
        }

        [[gnu::format(printf, 1, 2)]] std::string Format(const char* aFormat, ...)
        {
            std::array<char, 200> text{};
            va_list arguments;
            va_start(arguments, aFormat);
            std::vsnprintf(text.data(), text.size(), aFormat, arguments);
            va_end(arguments);
            return text.data();
        }

        std::optional<double> ParseNumber(std::string_view aText, double aMinimum, double aMaximum)
        {
            const std::string text(aText);
            char* end = nullptr;
            const double value = std::strtod(text.c_str(), &end);
            const bool isNumber = !text.empty() && end == text.c_str() + text.size() && std::isfinite(value);
            return (isNumber && value >= aMinimum && value <= aMaximum) ? std::optional(value) : std::nullopt;
        }

        /// True or false for the first or second word, otherwise nothing
        std::optional<bool> ParseChoice(std::string_view aText, std::string_view aTrue, std::string_view aFalse)
        {
            if (aText == aTrue)
            {
                return true;
            }
            return aText == aFalse ? std::optional(false) : std::nullopt;
        }

        std::optional<double> ParseTemp(std::string_view aText)
        {
            return ParseNumber(aText, -200.0, 1350.0);
        }

        std::string Usage(std::string_view aName)
        {
            const auto* const command = Find(COMMANDS, aName, &ConsoleCommand::name);
            return std::string("error: use ") + command->name + " " + command->arguments + "\n";
        }

        const char* ToText(ChipState aState)
        {
            return Find(CHIP_STATES, aState, &NamedChipState::state)->name.data();
        }

        std::string Describe(const ChipOutputs& aChip)
        {
            return Format("%s type %s, sensor %s", Find(CHIPS, aChip.chip, &NamedChip::chip)->name.data(),
                          Find(TYPES, aChip.inputs.type, &NamedType::type)->name.data(), ToText(aChip.inputs.state));
        }

        double ToSeconds(Millis aTime)
        {
            return std::chrono::duration<double>(aTime).count();
        }
    }

    Bench::Bench()
        : myWatchdogTimeout(WATCHDOG_TIMEOUT)
        , myMillivoltsPerAmp(MILLIVOLTS_PER_AMP)
        , myMiddleVolts(MIDDLE_VOLTS)
    {
        myModel.SetWatchdogTimeout(myWatchdogTimeout);
        PrivReset();
    }

    BenchOutputs Bench::Update(Millis anElapsed, const BenchInputs& anInputs)
    {
        // In reset the controller's pins float, and the pull-downs switch everything off
        BenchInputs inputs = anInputs;
        myResetTime = std::max(Millis{0}, myResetTime - anElapsed);
        const bool isControllerOff = myIsControllerOff || myResetTime > Millis{0};
        if (isControllerOff)
        {
            inputs = BenchInputs{};
            inputs.wave = anInputs.wave;
            myModel.Reset(); // Its supply also feeds the watchdog and latch
        }

        myTime += anElapsed;
        if (inputs.watchdogPulses > 0U)
        {
            myModel.PulseWatchdog();
        }
        const std::uint32_t samples = inputs.wave.samples - myWave.samples;
        const std::uint32_t conducting = inputs.wave.conducting - myWave.conducting;
        myModel.Heat(anElapsed, samples > 0U ? static_cast<double>(conducting) / static_cast<double>(samples) : 0.0);
        myModel.Switch(anElapsed, inputs.coils);
        PrivCount(anElapsed, inputs);
        PrivReportChanges(anElapsed, inputs);
        if (!isControllerOff)
        {
            PrivReportSilence(myPulseTime, anElapsed, inputs.watchdogPulses, "Watchdog pulses");
            PrivReportSilence(myKilnReadTime, anElapsed, inputs.kilnReads, "Kiln thermocouple reads");
            PrivReportSilence(myCaseReadTime, anElapsed, inputs.caseReads, "Case thermocouple reads");
        }
        myCoils = inputs.coils;
        myWave = inputs.wave;

        BenchOutputs result;
        result.wave = PrivGetWave();
        PrivUpdateChips();
        result.kilnChip = myKilnChip;
        result.caseChip = myCaseChip;
        result.mainsFrequency = static_cast<std::uint32_t>(std::lround(myModel.GetCondition(Condition::MainsFrequency)));
        result.isK1FeedbackClosed = myModel.IsK1FeedbackClosed();
        result.isK2FeedbackClosed = myModel.IsK2FeedbackClosed();
        result.isLidClosed = myModel.IsLidFeedbackClosed();
        result.isWatchdogTripped = myModel.IsWatchdogTripped();
        result.panel = PrivMovePanel(anElapsed);
        result.isControllerOff = isControllerOff;
        return result;
    }

    void Bench::PrivUpdateChips()
    {
        const auto update = [this](ChipOutputs& aChip, double aTemp)
        {
            aChip.inputs.probeTemp = aTemp;
            aChip.inputs.boardTemp = myModel.GetBoardTemp();
            if (aChip.chip == SensorChip::Max31855)
            {
                const double reported = ToMax31855Temp(aChip.inputs.type, aTemp, aChip.inputs.boardTemp);
                aChip.frame = EncodeMax31855(reported, aChip.inputs.boardTemp, aChip.inputs.state);
            }
        };
        update(myKilnChip, myModel.GetKilnProbeTemp());
        update(myCaseChip, myModel.GetCaseTemp());
    }

    WaveSettings Bench::PrivGetWave() const
    {
        constexpr double STEPS_PER_VOLT = 255.0 / SUPPLY_VOLTS;
        const double amps = myModel.Has(Fault::CurrentSensorDead) ? 0.0 : myModel.GetElementCurrent();
        const double peakVolts = amps * std::sqrt(2.0) * myMillivoltsPerAmp / 1000.0;
        const double samplesPerMs = myModel.GetCondition(Condition::MainsFrequency) * MainsWave::SAMPLES_PER_CYCLE / 1000.0;

        WaveSettings wave;
        wave.peak = static_cast<std::int32_t>(std::lround(peakVolts * STEPS_PER_VOLT * 256.0));
        wave.middle = static_cast<std::int32_t>(std::lround(myMiddleVolts * STEPS_PER_VOLT));
        wave.ssrDelay = static_cast<std::uint32_t>(std::lround(myModel.GetCondition(Condition::SsrDelay) * samplesPerMs));
        wave.canConduct = myModel.CanConduct();
        wave.isSsrStuckOn = myModel.Has(Fault::SsrStuckOn);
        wave.isSsrStuckOff = myModel.Has(Fault::SsrStuckOff);
        return wave;
    }

    std::string Bench::Execute(const Words& someWords)
    {
        if (someWords.empty())
        {
            return {};
        }
        const std::string_view name = someWords.front();
        const Words arguments(someWords.begin() + 1, someWords.end());
        const std::string_view first = arguments.empty() ? std::string_view() : arguments.front();

        if (name == "status" && arguments.empty())
        {
            return PrivStatus();
        }
        if (name == "normal" && arguments.empty())
        {
            return PrivNormal();
        }
        if (name == "kiln")
        {
            return PrivKiln(arguments);
        }
        if (name == "chip")
        {
            return PrivChip(arguments);
        }
        if (name == "sensor")
        {
            return PrivSensor(arguments);
        }
        if (name == "fault")
        {
            return PrivFault(arguments);
        }
        if (name == "set")
        {
            return PrivSet(arguments);
        }
        if (name == "panel")
        {
            return PrivPanel(arguments);
        }
        if (arguments.size() == 1U)
        {
            if (name == "case")
            {
                return PrivCase(first);
            }
            if (name == "button")
            {
                return PrivButton(first);
            }
            if (name == "watchdog")
            {
                return PrivWatchdog(first);
            }
            if (name == "watch")
            {
                return PrivWatch(first);
            }
            if (name == "power")
            {
                return PrivPower(first);
            }
            if (name == "lid")
            {
                if (const auto isOpen = ParseChoice(first, "open", "closed"))
                {
                    myModel.SetLid(*isOpen);
                    return "ok\n";
                }
            }
            if (name == "estop")
            {
                if (const auto isPressed = ParseChoice(first, "pressed", "released"))
                {
                    myModel.SetEstop(*isPressed);
                    return "ok\n";
                }
            }
            if (name == "thermal")
            {
                if (const auto isOpen = ParseChoice(first, "open", "closed"))
                {
                    myModel.SetCaseSwitch(*isOpen);
                    return "ok\n";
                }
            }
        }

        const bool isKnown = Find(COMMANDS, name, &ConsoleCommand::name) != COMMANDS.end();
        return isKnown ? Usage(name) : "error: unknown command\n";
    }

    std::string Bench::TakeEvents()
    {
        std::string events;
        events.swap(myEvents);
        return events;
    }

    std::vector<ConsoleCommand> Bench::GetCommands()
    {
        return {COMMANDS.begin(), COMMANDS.end()};
    }

    void Bench::PrivCount(Millis anElapsed, const BenchInputs& anInputs)
    {
        const auto second = static_cast<std::size_t>(myTime.count() / 1000);
        const auto previous = static_cast<std::size_t>((myTime - anElapsed).count() / 1000);
        Tally& tally = myTallies[second % SECONDS];
        if (second != previous)
        {
            tally = Tally{};
        }
        tally.samples += anInputs.wave.samples - myWave.samples;
        tally.ssrOn += anInputs.wave.ssrOn - myWave.ssrOn;
        tally.conducting += anInputs.wave.conducting - myWave.conducting;
        tally.switches += anInputs.wave.switches - myWave.switches;
        tally.pulses += anInputs.watchdogPulses;
        tally.kilnReads += anInputs.kilnReads;
        tally.caseReads += anInputs.caseReads;
    }

    void Bench::PrivReport(std::string_view aText)
    {
        if (myWatch != Watch::Off && myEvents.size() < MAX_EVENTS)
        {
            myEvents += Format("[%.3f] ", ToSeconds(myTime));
            myEvents += aText;
            myEvents += '\n';
        }
    }

    void Bench::PrivReportChanges(Millis anElapsed, const BenchInputs& anInputs)
    {
        const Coils& now = anInputs.coils;
        const bool isSwitching = anInputs.wave.switches != myWave.switches;
        if (isSwitching && myWatch == Watch::All)
        {
            PrivReport(anInputs.wave.isSsrOn ? "SSR on" : "SSR off");
        }
        const bool wasIdle = mySsrOffTime >= IDLE;
        mySsrOffTime = (isSwitching || anInputs.wave.isSsrOn) ? Millis{0} : mySsrOffTime + anElapsed;
        const bool isIdle = mySsrOffTime >= IDLE;
        if (isIdle != wasIdle)
        {
            PrivReport(isIdle ? "SSR has stayed off for 2 s" : "SSR started");
        }
        if (now.k1 != myCoils.k1)
        {
            PrivReport(now.k1 ? "K1 coil on" : "K1 coil off");
        }
        if (now.k2Hold != myCoils.k2Hold)
        {
            PrivReport(now.k2Hold ? "K2 enabled" : "K2 tripped by the controller");
        }
        if (myModel.IsLidFeedbackClosed() != myWasLidClosed)
        {
            myWasLidClosed = !myWasLidClosed;
            PrivReport(myWasLidClosed ? "Lid switch closed" : "Lid switch opened");
        }
        if (myModel.IsK1Closed() != myWasK1Closed)
        {
            myWasK1Closed = !myWasK1Closed;
            PrivReport(myWasK1Closed ? "K1 closed" : "K1 opened");
            // Opening the lid cuts K1 at once, which the controller can't prevent
            if (anInputs.wave.isSsrOn && myModel.IsK2Closed() && !myModel.IsLidOpen())
            {
                ++myLoadedMoves;
                PrivReport("WARNING: K1 moved while the SSR was on");
            }
        }
        if (myModel.IsK2Closed() != myWasK2Closed)
        {
            myWasK2Closed = !myWasK2Closed;
            PrivReport(myWasK2Closed ? "K2 closed" : "K2 opened");
        }
        if (myModel.IsWatchdogTripped() != myWasWatchdogTripped)
        {
            myWasWatchdogTripped = !myWasWatchdogTripped;
            PrivReport(myWasWatchdogTripped ? "Watchdog latch TRIPPED: press RESET" : "Watchdog latch cleared");
        }
    }

    void Bench::PrivReportSilence(Millis& aTime, Millis anElapsed, std::uint32_t aCount, std::string_view aName)
    {
        const bool wasSilent = aTime >= SILENCE;
        aTime = aCount > 0U ? Millis{0} : aTime + anElapsed;
        const bool isSilent = aTime >= SILENCE;
        if (isSilent != wasSilent)
        {
            PrivReport(std::string(aName) + (isSilent ? " stopped" : " started"));
        }
    }

    void Bench::PrivReset()
    {
        myModel.Reset();
        myTallies = {};
        myPulseTime = myKilnReadTime = myCaseReadTime = SILENCE; // Report when each starts
        mySsrOffTime = IDLE;
        myLoadedMoves = 0U;
    }

    std::string Bench::PrivStatus() const
    {
        Tally sum;
        for (const Tally& tally : myTallies)
        {
            sum.samples += tally.samples;
            sum.ssrOn += tally.ssrOn;
            sum.conducting += tally.conducting;
            sum.switches += tally.switches;
            sum.pulses += tally.pulses;
            sum.kilnReads += tally.kilnReads;
            sum.caseReads += tally.caseReads;
        }
        // The current second isn't complete yet
        const double seconds = std::clamp(ToSeconds(myTime), 0.001, static_cast<double>(SECONDS) - 1.0 + static_cast<double>(myTime.count() % 1000) / 1000.0);
        const auto perSecond = [seconds](std::uint32_t aCount) { return static_cast<double>(aCount) / seconds; };
        const double samples = std::max(1.0, static_cast<double>(sum.samples));
        const double msPerSample = 1000.0 / (myModel.GetCondition(Condition::MainsFrequency) * MainsWave::SAMPLES_PER_CYCLE);

        std::string text;
        text += Format("From the controller%s, over the last %.0f s\n", myIsControllerOff ? " (its power is off)" : "", seconds);
        text += Format("  SSR         %-3s  %.1f%% on, %.1f switches/s\n", myWave.isSsrOn ? "on" : "off",
                       static_cast<double>(sum.ssrOn) * 100.0 / samples, perSecond(sum.switches));
        text += Format("  Last pulse  %.1f ms on, last gap %.1f ms\n", myWave.lastOn * msPerSample, myWave.lastOff * msPerSample);
        text += Format("  K1 coil     %s\n", myCoils.k1 ? "on" : "off");
        text += Format("  K2          %s\n", myCoils.k2Hold ? "enabled" : "tripped");
        text += Format("  Watchdog    %.1f pulses/s\n", perSecond(sum.pulses));
        text += Format("  Reads       kiln %.1f/s, case %.1f/s\n", perSecond(sum.kilnReads), perSecond(sum.caseReads));
        text += "Furnace\n";
        text += Format("  Kiln        %.1f C%s, %s\n", myModel.GetKilnTemp(), myModel.IsKilnHeld() ? " held" : "", Describe(myKilnChip).c_str());
        text += Format("  Kiln probe  %.1f C\n", myModel.GetKilnProbeTemp());
        text += Format("  Case        %.1f C%s, %s\n", myModel.GetCaseTemp(), myModel.IsCaseHeld() ? " held" : "", Describe(myCaseChip).c_str());
        text += Format("  Current     %.1f A while on, flowing %.1f%% of the time\n", myModel.GetElementCurrent(), static_cast<double>(sum.conducting) * 100.0 / samples);
        text += Format("  K1          %s\n", myModel.IsK1Closed() ? "closed" : "open");
        text += Format("  K2          %s\n", myModel.IsK2Closed() ? "closed" : "open");
        text += Format("  Lid         %s\n", myModel.IsLidOpen() ? "OPEN" : "closed");
        text += Format("  Watchdog    %s\n", myModel.IsWatchdogTripped() ? "TRIPPED: use button reset" : (myModel.HasWatchdog() ? "ok" : "switched off"));
        text += Format("  E-stop      %s\n", myModel.IsEstopPressed() ? "PRESSED" : "released");
        text += Format("  Case switch %s\n", myModel.IsCaseSwitchOpen() ? "OPEN" : "closed");
        if (myLoadedMoves > 0U)
        {
            text += Format("  WARNING: K1 moved %u times while the SSR was on\n", static_cast<unsigned>(myLoadedMoves));
        }
        for (const NamedFault& fault : FAULTS)
        {
            if (myModel.Has(fault.fault))
            {
                text += Format("  Fault       %s\n", fault.name.data());
            }
        }
        return text;
    }

    std::string Bench::PrivKiln(const Words& someArguments)
    {
        const bool isHold = someArguments.size() == 2U && someArguments[0] == "hold";
        if (someArguments.size() != 1U && !isHold)
        {
            return Usage("kiln");
        }
        if (someArguments[0] == "auto")
        {
            myModel.HoldKilnTemp(std::nullopt);
            return "ok\n";
        }
        const auto temp = ParseTemp(someArguments.back());
        if (!temp)
        {
            return Usage("kiln");
        }
        if (isHold)
        {
            myModel.HoldKilnTemp(temp);
        }
        else
        {
            myModel.SetKilnTemp(*temp);
        }
        return "ok\n";
    }

    std::string Bench::PrivCase(std::string_view aValue)
    {
        const auto temp = ParseTemp(aValue);
        if (!temp && aValue != "auto")
        {
            return Usage("case");
        }
        myModel.HoldCaseTemp(temp);
        return "ok\n";
    }

    std::string Bench::PrivChip(const Words& someArguments)
    {
        if (someArguments.size() != 2U && someArguments.size() != 3U)
        {
            return Usage("chip");
        }
        const auto isKiln = ParseChoice(someArguments[0], "kiln", "case");
        const auto* const chip = Find(CHIPS, someArguments[1], &NamedChip::name);
        const auto* const type = someArguments.size() == 3U ? Find(TYPES, someArguments[2], &NamedType::name) : TYPES.begin();
        if (!isKiln || chip == CHIPS.end() || type == TYPES.end())
        {
            return Usage("chip");
        }
        if (chip->chip == SensorChip::Max31855 && type->type == ThermocoupleType::B)
        {
            return "error: there's no MAX31855 for type B\n";
        }
        ChipOutputs& fitted = *isKiln ? myKilnChip : myCaseChip;
        fitted.chip = chip->chip;
        fitted.inputs.type = type->type;
        ++fitted.inputs.supplyDips; // A new chip has no settings
        return "ok\n";
    }

    std::string Bench::PrivSensor(const Words& someArguments)
    {
        if (someArguments.size() != 2U)
        {
            return Usage("sensor");
        }
        const auto isKiln = ParseChoice(someArguments[0], "kiln", "case");
        const auto* const state = Find(CHIP_STATES, someArguments[1], &NamedChipState::name);
        const bool isDip = someArguments[1] == "dip";
        if (!isKiln || (state == CHIP_STATES.end() && !isDip))
        {
            return Usage("sensor");
        }
        Max31856Inputs& inputs = (*isKiln ? myKilnChip : myCaseChip).inputs;
        if (isDip)
        {
            ++inputs.supplyDips;
        }
        else
        {
            inputs.state = state->state;
        }
        return "ok\n";
    }

    std::string Bench::PrivFault(const Words& someArguments)
    {
        if (someArguments.empty())
        {
            std::string text;
            for (const NamedFault& fault : FAULTS)
            {
                text += Format("  %-19s %s\n", fault.name.data(), myModel.Has(fault.fault) ? "ON" : "off");
            }
            return text;
        }
        const auto* const fault = Find(FAULTS, someArguments[0], &NamedFault::name);
        const auto isOn = someArguments.size() == 2U ? ParseChoice(someArguments[1], "on", "off") : std::nullopt;
        if (fault == FAULTS.end() || !isOn)
        {
            return Usage("fault");
        }
        myModel.SetFault(fault->fault, *isOn);
        return "ok\n";
    }

    std::string Bench::PrivSet(const Words& someArguments)
    {
        struct Signal
        {
            ConditionLimits limits;
            double& value;
        };
        // How the current sensor's circuit turns amps into volts
        const std::array<Signal, 2> signals{{
            {{"ct", "Current sensor signal in mV per amp", MILLIVOLTS_PER_AMP, 0.1, 1000.0}, myMillivoltsPerAmp},
            {{"ct-middle", "Current sensor signal at no current, in V", MIDDLE_VOLTS, 0.0, SUPPLY_VOLTS}, myMiddleVolts},
        }};
        const auto describe = [](const ConditionLimits& aLimits, double aValue)
        {
            return Format("  %-14s %-8g %s, %g to %g\n", aLimits.name, aValue, aLimits.help, aLimits.lowest, aLimits.highest);
        };

        if (someArguments.empty())
        {
            std::string text;
            for (std::size_t i = 0U; i < CONDITIONS.size(); ++i)
            {
                text += describe(CONDITIONS[i], myModel.GetCondition(static_cast<Condition>(i)));
            }
            for (const Signal& signal : signals)
            {
                text += describe(signal.limits, signal.value);
            }
            return text;
        }
        if (someArguments.size() != 2U)
        {
            return Usage("set");
        }

        const auto refuse = [](const ConditionLimits& aLimits)
        {
            return Format("error: %s goes from %g to %g\n", aLimits.name, aLimits.lowest, aLimits.highest);
        };
        for (std::size_t i = 0U; i < CONDITIONS.size(); ++i)
        {
            const ConditionLimits& limits = CONDITIONS[i];
            if (someArguments[0] == limits.name)
            {
                const auto value = ParseNumber(someArguments[1], limits.lowest, limits.highest);
                if (!value)
                {
                    return refuse(limits);
                }
                myModel.SetCondition(static_cast<Condition>(i), *value);
                return "ok\n";
            }
        }
        for (const Signal& signal : signals)
        {
            if (someArguments[0] == signal.limits.name)
            {
                const auto value = ParseNumber(someArguments[1], signal.limits.lowest, signal.limits.highest);
                if (!value)
                {
                    return refuse(signal.limits);
                }
                signal.value = *value;
                return "ok\n";
            }
        }
        return Usage("set");
    }

    std::string Bench::PrivWatch(std::string_view aValue)
    {
        if (aValue == "all")
        {
            myWatch = Watch::All;
            return "ok\n";
        }
        const auto isOn = ParseChoice(aValue, "on", "off");
        if (!isOn)
        {
            return Usage("watch");
        }
        myWatch = *isOn ? Watch::On : Watch::Off;
        return "ok\n";
    }

    std::string Bench::PrivPower(std::string_view aValue)
    {
        const auto isOn = ParseChoice(aValue, "on", "off");
        if (!isOn)
        {
            return Usage("power");
        }
        myIsControllerOff = !*isOn;
        PrivReset();
        return "ok\n";
    }

    std::string Bench::PrivButton(std::string_view aName)
    {
        if (aName == "reset")
        {
            myResetTime = RESET_PRESS;
            PrivReset();
            return "ok\n";
        }
        const auto isOn = ParseChoice(aName, "on", "off");
        if (!isOn)
        {
            return Usage("button");
        }
        if (!*isOn)
        {
            myModel.PressOff();
            return "ok\n";
        }

        myModel.PressOn();
        std::string blocks;
        blocks += myCoils.k2Hold ? "" : ", the controller is holding it open";
        blocks += myModel.IsWatchdogTripped() ? ", the watchdog latch has tripped" : "";
        blocks += myModel.IsEstopPressed() ? ", the E-stop is pressed" : "";
        blocks += myModel.IsCaseSwitchOpen() ? ", the case switch is open" : "";
        return blocks.empty() ? "ok\n" : "K2 can't close: " + blocks.substr(2) + "\n";
    }

    std::string Bench::PrivWatchdog(std::string_view aValue)
    {
        const auto isOn = ParseChoice(aValue, "on", "off");
        const auto seconds = ParseNumber(aValue, 0.1, 100.0);
        if (!isOn && !seconds)
        {
            return Usage("watchdog");
        }
        myWatchdogTimeout = seconds ? Millis(std::lround(*seconds * 1000.0)) : myWatchdogTimeout;
        myModel.SetWatchdogTimeout(isOn.value_or(true) ? std::optional(myWatchdogTimeout) : std::nullopt);
        return "ok\n";
    }

    std::string Bench::PrivPanel(const Words& someArguments)
    {
        const std::string_view name = someArguments.empty() ? std::string_view{} : someArguments.front();
        const std::string_view value = someArguments.size() > 1U ? someArguments[1] : std::string_view{};

        if (name == "left" || name == "right")
        {
            const std::optional<double> clicks = value.empty() ? 1.0 : ParseNumber(value, 1.0, 100.0);
            if (!clicks || someArguments.size() > 2U)
            {
                return Usage("panel");
            }
            myIsTurningRight = name == "right";
            myTurnTime = CLICK_TIME * static_cast<std::int64_t>(*clicks);
            return "ok\n";
        }

        const auto choose = [name](PanelContacts& someContacts) {
            return name == "start" ? &someContacts.start : name == "stop" ? &someContacts.stop : name == "press" ? &someContacts.knob : nullptr;
        };
        bool* const held = choose(myHeld);
        if (held == nullptr || someArguments.size() > 2U || (!value.empty() && value != "hold" && value != "release"))
        {
            return Usage("panel");
        }
        if (!value.empty())
        {
            *held = value == "hold";
            return "ok\n";
        }
        myPressed = PanelContacts{};
        *choose(myPressed) = true;
        myPressTime = PANEL_PRESS;
        return *held ? "ok, but it's already held\n" : "ok\n";
    }

    PanelContacts Bench::PrivMovePanel(Millis anElapsed)
    {
        PanelContacts contacts = myHeld;
        if (myPressTime > Millis{0})
        {
            contacts.start = contacts.start || myPressed.start;
            contacts.stop = contacts.stop || myPressed.stop;
            contacts.knob = contacts.knob || myPressed.knob;
        }
        if (myTurnTime > Millis{0})
        {
            // Turning right closes A first: A, both, B, and then neither until the next click
            const auto phase = (CLICK_TIME - Millis{1} - (myTurnTime - Millis{1}) % CLICK_TIME) / QUARTER_CLICK;
            const bool isFirstClosed = phase == 0 || phase == 1;
            const bool isSecondClosed = phase == 1 || phase == 2;
            contacts.encoderA = myIsTurningRight ? isFirstClosed : isSecondClosed;
            contacts.encoderB = myIsTurningRight ? isSecondClosed : isFirstClosed;
        }
        myPressTime = std::max(Millis{0}, myPressTime - anElapsed);
        myTurnTime = std::max(Millis{0}, myTurnTime - anElapsed);
        return contacts;
    }

    std::string Bench::PrivNormal()
    {
        myHeld = PanelContacts{};
        myModel.ClearFaults();
        myModel.HoldKilnTemp(std::nullopt);
        myModel.HoldCaseTemp(std::nullopt);
        myModel.SetEstop(false);
        myModel.SetCaseSwitch(false);
        myModel.SetLid(false);
        for (std::size_t i = 0U; i < CONDITIONS.size(); ++i)
        {
            myModel.SetCondition(static_cast<Condition>(i), CONDITIONS[i].normal);
        }
        myMillivoltsPerAmp = MILLIVOLTS_PER_AMP;
        myMiddleVolts = MIDDLE_VOLTS;
        myKilnChip.inputs.state = ChipState::Ok;
        myCaseChip.inputs.state = ChipState::Ok;
        return "ok\n";
    }
}
