#include "FurnaceBench/Bench.hpp"

#include <driver/dac_oneshot.h>
#include <driver/gpio.h>
#include <driver/gptimer.h>
#include <driver/spi_slave.h>
#include <esp_check.h>
#include <esp_console.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    using namespace FurnaceBench;

    // Wiring: see README.md. GPIO 0, 2, 5, 12, and 15 affect how the chip starts, so only the knob uses any of them
    constexpr gpio_num_t SSR = GPIO_NUM_32;
    constexpr gpio_num_t K1_COIL = GPIO_NUM_39;
    constexpr gpio_num_t K2_HOLD = GPIO_NUM_34;
    constexpr gpio_num_t WATCHDOG = GPIO_NUM_35;
    constexpr gpio_num_t THERMOCOUPLE_CLOCK = GPIO_NUM_18;
    constexpr gpio_num_t THERMOCOUPLE_SETTINGS = GPIO_NUM_36; ///< To a MAX31856. A MAX31855 doesn't use it
    constexpr gpio_num_t KILN_SELECT = GPIO_NUM_19;
    constexpr gpio_num_t CASE_SELECT = GPIO_NUM_21;
    constexpr gpio_num_t KILN_DATA = GPIO_NUM_22;
    constexpr gpio_num_t CASE_DATA = GPIO_NUM_23;
    constexpr gpio_num_t K1_FEEDBACK = GPIO_NUM_4;
    constexpr gpio_num_t K2_FEEDBACK = GPIO_NUM_13;
    constexpr gpio_num_t WATCHDOG_TRIPPED = GPIO_NUM_14;
    constexpr gpio_num_t LID = GPIO_NUM_16;
    constexpr gpio_num_t CONTROLLER_RESET = GPIO_NUM_17;
    constexpr gpio_num_t PANEL_START = GPIO_NUM_26;
    constexpr gpio_num_t PANEL_STOP = GPIO_NUM_27;
    constexpr gpio_num_t PANEL_KNOB = GPIO_NUM_33;
    constexpr gpio_num_t ENCODER_A = GPIO_NUM_5;
    constexpr gpio_num_t ENCODER_B = GPIO_NUM_15;
    constexpr dac_channel_t CURRENT = DAC_CHAN_0; // GPIO 25

    struct Wire
    {
        const char* name;
        gpio_num_t pin;
        const char* controllerPin;
        const char* high;
        const char* low;
    };

    constexpr std::array<Wire, 14> WIRES{{
        {"SSR", SSR, "4", "on", "off"},
        {"K1 coil", K1_COIL, "5", "on", "off"},
        {"K2 trip relay", K2_HOLD, "6", "enabled", "tripped"},
        {"Watchdog pulse", WATCHDOG, "7", "high", "low"},
        {"K1 feedback", K1_FEEDBACK, "15", "closed", "open"},
        {"K2 feedback", K2_FEEDBACK, "16", "closed", "open"},
        {"Watchdog latch", WATCHDOG_TRIPPED, "17", "tripped", "ok"},
        {"Lid switch", LID, "21", "closed", "open"},
        {"Controller reset", CONTROLLER_RESET, "EN", "running", "held in reset"},
        {"Panel START", PANEL_START, "2", "released", "pressed"},
        {"Panel STOP", PANEL_STOP, "14", "released", "pressed"},
        {"Knob push", PANEL_KNOB, "42", "released", "pressed"},
        {"Knob A", ENCODER_A, "40", "open", "closed"},
        {"Knob B", ENCODER_B, "41", "open", "closed"},
    }};

    constexpr std::uint32_t TIMER_FREQUENCY = 10'000'000U;
    constexpr TickType_t BENCH_PERIOD = pdMS_TO_TICKS(5);

    /// One emulated thermocouple chip
    struct Chip
    {
        spi_host_device_t host;
        gpio_num_t select;
        gpio_num_t data;
        const char* name;
        std::mutex mutex{};
        ChipOutputs outputs{}; ///< Shared, so lock the mutex
        std::atomic<std::uint32_t> reads{0U};
    };

    Chip ourKilnChip{SPI2_HOST, KILN_SELECT, KILN_DATA, "kiln chip"};
    Chip ourCaseChip{SPI3_HOST, CASE_SELECT, CASE_DATA, "case chip"};

    // Shared with the wave's interrupt
    portMUX_TYPE ourWaveLock = portMUX_INITIALIZER_UNLOCKED;
    MainsWave ourWave;
    WaveSettings ourWaveSettings;

    std::atomic<std::uint32_t> ourWatchdogPulses{0U};

    // Shared by the bench task and the console
    std::mutex ourBenchMutex;

    Bench& GetBench()
    {
        static Bench bench;
        return bench;
    }

    bool IRAM_ATTR OnWaveTimer(gptimer_handle_t, const gptimer_alarm_event_data_t*, void* aContext)
    {
        const bool isSsrOn = gpio_get_level(SSR) != 0;
        portENTER_CRITICAL_ISR(&ourWaveLock);
        const std::uint8_t output = ourWave.Step(isSsrOn, ourWaveSettings);
        portEXIT_CRITICAL_ISR(&ourWaveLock);
        dac_oneshot_output_voltage(static_cast<dac_oneshot_handle_t>(aContext), output);
        return false;
    }

    void IRAM_ATTR OnWatchdogPulse(void*)
    {
        ourWatchdogPulses.fetch_add(1U, std::memory_order_relaxed);
    }

    void SetWaveFrequency(gptimer_handle_t aTimer, std::uint32_t aMainsFrequency)
    {
        const std::uint32_t samplesPerSecond = aMainsFrequency * MainsWave::SAMPLES_PER_CYCLE;
        gptimer_alarm_config_t alarm{};
        alarm.alarm_count = (TIMER_FREQUENCY + samplesPerSecond / 2U) / samplesPerSecond;
        alarm.flags.auto_reload_on_alarm = true;
        ESP_ERROR_CHECK(gptimer_set_alarm_action(aTimer, &alarm));
    }

    gptimer_handle_t StartWave(std::uint32_t aMainsFrequency)
    {
        dac_oneshot_config_t dacConfig{};
        dacConfig.chan_id = CURRENT;
        dac_oneshot_handle_t dac = nullptr;
        ESP_ERROR_CHECK(dac_oneshot_new_channel(&dacConfig, &dac));

        gptimer_config_t config{};
        config.clk_src = GPTIMER_CLK_SRC_DEFAULT;
        config.direction = GPTIMER_COUNT_UP;
        config.resolution_hz = TIMER_FREQUENCY;
        gptimer_handle_t timer = nullptr;
        ESP_ERROR_CHECK(gptimer_new_timer(&config, &timer));
        gptimer_event_callbacks_t callbacks{};
        callbacks.on_alarm = OnWaveTimer;
        ESP_ERROR_CHECK(gptimer_register_event_callbacks(timer, &callbacks, dac));
        SetWaveFrequency(timer, aMainsFrequency);
        ESP_ERROR_CHECK(gptimer_enable(timer));
        ESP_ERROR_CHECK(gptimer_start(timer));
        return timer;
    }

    void StartSpi(const Chip& aChip, SensorChip aKind)
    {
        spi_bus_config_t bus{};
        bus.mosi_io_num = THERMOCOUPLE_SETTINGS;
        bus.miso_io_num = aChip.data;
        bus.sclk_io_num = THERMOCOUPLE_CLOCK;
        bus.quadwp_io_num = -1;
        bus.quadhd_io_num = -1;
        spi_slave_interface_config_t slave{};
        slave.mode = aKind == SensorChip::Max31856 ? 1U : 0U;
        slave.spics_io_num = aChip.select;
        slave.queue_size = 1;
        ESP_ERROR_CHECK(spi_slave_initialize(aChip.host, &bus, &slave, SPI_DMA_DISABLED));
        ESP_ERROR_CHECK(gpio_set_pull_mode(aChip.select, GPIO_PULLUP_ONLY)); // Not selected while the controller is in reset
    }

    ChipOutputs GetOutputs(Chip& aChip)
    {
        const std::scoped_lock lock(aChip.mutex);
        return aChip.outputs;
    }

    void SetOutputs(Chip& aChip, const ChipOutputs& someOutputs)
    {
        const std::scoped_lock lock(aChip.mutex);
        aChip.outputs = someOutputs;
    }

    /// Answers the controller. An ESP32 can't look up an answer during a transfer, so each one is ready before the transfer
    /// starts, from just after the one before. For a MAX31856 it's always register 0 onwards, which is all the controller asks for
    void RunChip(void* aContext)
    {
        constexpr std::size_t MAX31855_BYTES = 4U;
        constexpr std::size_t MAX31856_BYTES = Max31856::REGISTERS + 1U;
        constexpr std::size_t BUFFER = 20U; // Whole words, as the SPI driver needs
        Chip& chip = *static_cast<Chip*>(aContext);
        Max31856 registers;
        SensorChip kind = GetOutputs(chip).chip;
        StartSpi(chip, kind);

        while (true)
        {
            const ChipOutputs outputs = GetOutputs(chip);
            if (outputs.chip != kind)
            {
                kind = outputs.chip;
                ESP_ERROR_CHECK(spi_slave_free(chip.host));
                StartSpi(chip, kind);
            }
            const bool isMax31856 = kind == SensorChip::Max31856;
            registers.SetInputs(outputs.inputs);

            alignas(4) std::array<std::uint8_t, BUFFER> answer{};
            alignas(4) std::array<std::uint8_t, BUFFER> request{};
            if (isMax31856)
            {
                const auto bytes = registers.GetAnswer();
                std::copy(bytes.begin(), bytes.end(), answer.begin());
            }
            else
            {
                const std::uint32_t frame = __builtin_bswap32(outputs.frame); // The top bit goes first
                std::memcpy(answer.data(), &frame, MAX31855_BYTES);
            }

            spi_slave_transaction_t transaction{};
            transaction.length = BUFFER * 8U;
            transaction.tx_buffer = answer.data();
            transaction.rx_buffer = request.data();
            ESP_ERROR_CHECK(spi_slave_transmit(chip.host, &transaction, portMAX_DELAY));

            const std::size_t count = transaction.trans_len / 8U;
            const bool isWriting = isMax31856 && (request[0] & 0x80U) != 0U;
            if (isMax31856)
            {
                registers.Receive(request.data(), std::min(count, BUFFER));
            }
            if (transaction.trans_len == (isMax31856 ? MAX31856_BYTES : MAX31855_BYTES) * 8U && !isWriting)
            {
                chip.reads.fetch_add(1U);
            }
        }
    }

    void StartChip(Chip& aChip)
    {
        xTaskCreatePinnedToCore(RunChip, aChip.name, 4096, &aChip, 10, nullptr, 1);
    }

    void SetUpPins()
    {
        // These only pull down, like a closed contact. Released before switching to output, so nothing is pressed as this starts
        gpio_config_t contacts{};
        for (const gpio_num_t pin : {CONTROLLER_RESET, PANEL_START, PANEL_STOP, PANEL_KNOB, ENCODER_A, ENCODER_B})
        {
            gpio_set_level(pin, 1);
            contacts.pin_bit_mask |= 1ULL << pin;
        }
        contacts.mode = GPIO_MODE_INPUT_OUTPUT_OD;
        ESP_ERROR_CHECK(gpio_config(&contacts));

        gpio_config_t inputs{};
        inputs.pin_bit_mask = (1ULL << SSR) | (1ULL << K1_COIL) | (1ULL << K2_HOLD) | (1ULL << WATCHDOG);
        inputs.mode = GPIO_MODE_INPUT;
        ESP_ERROR_CHECK(gpio_config(&inputs)); // GPIO 34 to 39 have no pull-downs of their own, so they need resistors
        ESP_ERROR_CHECK(gpio_set_pull_mode(SSR, GPIO_PULLDOWN_ONLY)); // As on the real relay drivers

        gpio_config_t outputs{};
        outputs.pin_bit_mask = (1ULL << K1_FEEDBACK) | (1ULL << K2_FEEDBACK) | (1ULL << WATCHDOG_TRIPPED) | (1ULL << LID);
        outputs.mode = GPIO_MODE_INPUT_OUTPUT; // Input too, so "wiring" can show the real level
        ESP_ERROR_CHECK(gpio_config(&outputs));

        ESP_ERROR_CHECK(gpio_set_intr_type(WATCHDOG, GPIO_INTR_NEGEDGE)); // The watchdog chip counts falling edges
        ESP_ERROR_CHECK(gpio_install_isr_service(0));
        ESP_ERROR_CHECK(gpio_isr_handler_add(WATCHDOG, OnWatchdogPulse, nullptr));
    }

    void RunBench(void*)
    {
        std::uint32_t frequency = 60U;
        const gptimer_handle_t timer = StartWave(frequency);
        std::uint32_t pulses = ourWatchdogPulses.load();
        std::uint32_t kilnReads = ourKilnChip.reads.load();
        std::uint32_t caseReads = ourCaseChip.reads.load();
        std::int64_t time = esp_timer_get_time() / 1000;
        TickType_t wakeTime = xTaskGetTickCount();

        while (true)
        {
            xTaskDelayUntil(&wakeTime, BENCH_PERIOD);

            BenchInputs inputs;
            inputs.coils.k1 = gpio_get_level(K1_COIL) != 0;
            inputs.coils.k2Hold = gpio_get_level(K2_HOLD) != 0;
            inputs.watchdogPulses = ourWatchdogPulses.load() - pulses;
            inputs.kilnReads = ourKilnChip.reads.load() - kilnReads;
            inputs.caseReads = ourCaseChip.reads.load() - caseReads;
            pulses += inputs.watchdogPulses;
            kilnReads += inputs.kilnReads;
            caseReads += inputs.caseReads;
            portENTER_CRITICAL(&ourWaveLock);
            inputs.wave = ourWave.GetCounts();
            portEXIT_CRITICAL(&ourWaveLock);

            const std::int64_t now = esp_timer_get_time() / 1000;
            BenchOutputs outputs;
            std::string events;
            {
                const std::scoped_lock lock(ourBenchMutex);
                outputs = GetBench().Update(Millis{now - time}, inputs);
                events = GetBench().TakeEvents();
            }
            time = now;

            portENTER_CRITICAL(&ourWaveLock);
            ourWaveSettings = outputs.wave;
            portEXIT_CRITICAL(&ourWaveLock);
            SetOutputs(ourKilnChip, outputs.kilnChip);
            SetOutputs(ourCaseChip, outputs.caseChip);
            gpio_set_level(K1_FEEDBACK, outputs.isK1FeedbackClosed ? 1U : 0U);
            gpio_set_level(K2_FEEDBACK, outputs.isK2FeedbackClosed ? 1U : 0U);
            gpio_set_level(LID, outputs.isLidClosed ? 1U : 0U);
            gpio_set_level(WATCHDOG_TRIPPED, outputs.isWatchdogTripped ? 1U : 0U);
            gpio_set_level(CONTROLLER_RESET, outputs.isControllerOff ? 0U : 1U);
            gpio_set_level(PANEL_START, outputs.panel.start ? 0U : 1U);
            gpio_set_level(PANEL_STOP, outputs.panel.stop ? 0U : 1U);
            gpio_set_level(PANEL_KNOB, outputs.panel.knob ? 0U : 1U);
            gpio_set_level(ENCODER_A, outputs.panel.encoderA ? 0U : 1U);
            gpio_set_level(ENCODER_B, outputs.panel.encoderB ? 0U : 1U);
            if (outputs.mainsFrequency != frequency)
            {
                frequency = outputs.mainsFrequency;
                SetWaveFrequency(timer, frequency);
            }

            if (!events.empty())
            {
                std::printf("\r%s", events.c_str());
                std::fflush(stdout);
            }
        }
    }

    int RunCommand(int aCount, char** someWords)
    {
        const std::vector<std::string_view> words(someWords, someWords + aCount);
        std::string answer;
        {
            const std::scoped_lock lock(ourBenchMutex);
            answer = GetBench().Execute(words);
        }
        std::fputs(answer.c_str(), stdout);
        return 0; // Mistakes are already explained
    }

    int ShowWiring(int, char**)
    {
        std::printf("%-18s %-10s %-10s %s\n", "Signal", "This pin", "Main pin", "Now");
        for (const Wire& wire : WIRES)
        {
            std::printf("%-18s %-10d %-10s %s\n", wire.name, static_cast<int>(wire.pin), wire.controllerPin,
                        gpio_get_level(wire.pin) != 0 ? wire.high : wire.low);
        }
        std::printf("%-18s %-10d %-10s %s\n", "Chip settings", static_cast<int>(THERMOCOUPLE_SETTINGS), "18", "only for a MAX31856");
        std::printf("%-18s %-10d %-10s %lu whole reads\n", "Kiln chip select", static_cast<int>(KILN_SELECT), "10",
                    static_cast<unsigned long>(ourKilnChip.reads.load()));
        std::printf("%-18s %-10d %-10s %lu whole reads\n", "Case chip select", static_cast<int>(CASE_SELECT), "11",
                    static_cast<unsigned long>(ourCaseChip.reads.load()));
        return 0;
    }

    void StartConsole()
    {
        esp_console_repl_config_t config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
        config.prompt = "bench>";
        config.task_stack_size = 8192;
        esp_console_dev_uart_config_t uart = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
        esp_console_repl_t* repl = nullptr;
        ESP_ERROR_CHECK(esp_console_new_repl_uart(&uart, &config, &repl));

        for (const ConsoleCommand& command : Bench::GetCommands())
        {
            esp_console_cmd_t entry{};
            entry.command = command.name;
            entry.help = command.help;
            entry.hint = command.arguments;
            entry.func = RunCommand;
            ESP_ERROR_CHECK(esp_console_cmd_register(&entry));
        }
        esp_console_cmd_t wiring{};
        wiring.command = "wiring";
        wiring.help = "Show each wire to the main ESP32, and its level now";
        wiring.func = ShowWiring;
        ESP_ERROR_CHECK(esp_console_cmd_register(&wiring));

        std::printf("\nHardware simulator. Type help for the commands\n");
        ESP_ERROR_CHECK(esp_console_start_repl(repl));
    }
}

extern "C" void app_main()
{
    SetUpPins();
    const BenchOutputs start = GetBench().Update(Millis{0}, BenchInputs{});
    SetOutputs(ourKilnChip, start.kilnChip); // The first reads are answered with these
    SetOutputs(ourCaseChip, start.caseChip);
    StartChip(ourKilnChip);
    StartChip(ourCaseChip);
    // On the other core from the console, so that printing doesn't delay the wave
    xTaskCreatePinnedToCore(RunBench, "bench", 8192, nullptr, 5, nullptr, 1);
    StartConsole();
}
