// Checks the SSR's driver and the file store on an ESP32-S3, then writes until the power is cut. run.sh does the cutting, and reads the output
#include "EspLogBackend.hpp"
#include "LittleFsFileStore.hpp"
#include "SsrDriver.hpp"

#include <esp_attr.h>
#include <esp_private/cache_utils.h>
#include <esp_rom_uart.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
    using HeatTreatFurnace::Storage::FileList;
    using HeatTreatFurnace::Storage::Folder;

    constexpr const char* REPLACED = "replaced.json";
    constexpr const char* APPENDED = "appended.csv";
    constexpr std::size_t LINE = 8U;

    Esp32::EspLogBackend gLogBackend(HeatTreatFurnace::Log::LogLevel::Info);
    HeatTreatFurnace::Log::LogService gLogger(&gLogBackend);
    Esp32::LittleFsFileStore gFiles(gLogger);
    etl::string<6000> gText;
    FileList gList;
    int gFailures = 0;

    void Check(bool anIsRight, const char* aWhat)
    {
        if (!anIsRight)
        {
            std::printf("FAIL %s\n", aWhat);
            ++gFailures;
        }
    }

    bool Has(Folder aFolder, const char* aName)
    {
        gFiles.List(aFolder, gList);
        return std::any_of(gList.begin(), gList.end(), [aName](const auto& aFile) { return aFile.name == aName; });
    }

    using HeatTreatFurnace::Control::Micros;
    using HeatTreatFurnace::Control::SsrCommand;
    using HeatTreatFurnace::Control::SsrMode;
    using HeatTreatFurnace::Control::SsrStatus;

    Esp32::CurrentSensor gCurrent;
    Esp32::SsrDriver gSsr(GPIO_NUM_4, gCurrent);

    /// What the driver last set the pin to. The emulator has no pins to read
    bool IsOn()
    {
        return gSsr.GetStatus().isOn;
    }

    /// As a flash write does: nothing in flash can run, on either core
    IRAM_ATTR void HoldFlash(Micros aTime)
    {
        spi_flash_disable_interrupts_caches_and_other_cpu();
        const std::int64_t end = esp_timer_get_time() + aTime.count();
        while (esp_timer_get_time() < end)
        {
        }
        spi_flash_enable_interrupts_caches_and_other_cpu();
    }

    /// Renews the command every 100 ms, as the control loop does
    void Regulate(SsrCommand aCommand, int aCycles, bool anIsFlashBusy)
    {
        for (int i = 0; i < aCycles; ++i)
        {
            gSsr.Set(aCommand);
            if (anIsFlashBusy)
            {
                HoldFlash(Micros{95'000});
            }
            vTaskDelay(pdMS_TO_TICKS(anIsFlashBusy ? 5 : 100)); // The tick stops while the flash is held
        }
    }

    void CheckSsr()
    {
        Check(gSsr.Start() == ESP_OK, "start the SSR's timer");
        SsrCommand command;
        command.mode = SsrMode::Regulate;
        command.power = 3333; // 2 cycles of the 6 in each window
        for (const bool isFlashBusy : {false, true})
        {
            const SsrStatus before = gSsr.GetStatus();
            Regulate(command, 20, isFlashBusy);
            const SsrStatus after = gSsr.GetStatus();
            const double share = static_cast<double>((after.windowsOnTime - before.windowsOnTime).count()) /
                                 static_cast<double>((after.windowsTime - before.windowsTime).count());
            std::printf("SSR flash %s: %u windows, on for %.1f%%\n", isFlashBusy ? "busy" : "free",
                        static_cast<unsigned>(after.windows - before.windows), share * 100.0);
            Check(after.windows - before.windows >= 15U, "SSR windows");
            Check(share > 0.30 && share < 0.37, "SSR power");
        }

        // These pulses are too short to measure, so the timer makes a longer one every 5 s
        Regulate(command, 25, false);
        Check(gCurrent.onRequests > 0 && gCurrent.offRequests > 0, "SSR asks for measurements");

        // The control loop stops, with the SSR on
        command.mode = SsrMode::On;
        gSsr.Set(command);
        const std::int64_t start = esp_timer_get_time();
        HoldFlash(Micros{400'000});
        Check(IsOn(), "SSR stays on through a flash write");
        while (IsOn() && esp_timer_get_time() - start < 3'000'000)
        {
            vTaskDelay(1);
        }
        const int offAfter = static_cast<int>((esp_timer_get_time() - start) / 1000);
        std::printf("SSR off %d ms after the last command\n", offAfter);
        Check(offAfter >= 990 && offAfter < 1100, "SSR switches off by itself");

        gSsr.Set(command);
        Check(IsOn(), "SSR on again");
        command.mode = SsrMode::Off;
        gSsr.Set(command);
        Check(!IsOn(), "SSR off at once");
    }

    void CheckStore()
    {
        constexpr Folder FOLDER = Folder::Profiles;
        Check(!gFiles.GetSize(FOLDER, "none"), "size of a missing file");
        Check(!gFiles.Read(FOLDER, "none", 0U, gText), "read a missing file");
        Check(!gFiles.Remove(FOLDER, "none"), "remove a missing file");

        Check(gFiles.Write(FOLDER, "b.json", "first, longer"), "write");
        Check(gFiles.Write(FOLDER, "b.json", "second"), "replace");
        Check(gFiles.Read(FOLDER, "b.json", 0U, gText) && gText == "second", "read");
        Check(gFiles.Read(FOLDER, "b.json", 3U, gText) && gText == "ond", "read from an offset");
        Check(gFiles.Read(FOLDER, "b.json", 100U, gText) && gText.empty(), "read past the end");
        etl::string<4> small;
        Check(gFiles.Read(FOLDER, "b.json", 0U, small) && small == "seco", "read part of a file");
        Check(gFiles.GetSize(FOLDER, "b.json") == 6U, "size");

        Check(gFiles.Append(FOLDER, "a.json", "one") && gFiles.Append(FOLDER, "a.json", "two"), "append");
        Check(gFiles.Read(FOLDER, "a.json", 0U, gText) && gText == "onetwo", "read what was appended");
        Check(gFiles.Write(FOLDER, "empty", ""), "write an empty file");
        Check(gFiles.GetSize(FOLDER, "empty") == 0U, "size of an empty file");
        gFiles.List(FOLDER, gList);
        Check(gList.size() == 3U && gList[0].name == "a.json" && gList[1].name == "b.json" && gList[1].size == 6U, "list in order");
        Check(!Has(Folder::Logs, "a.json"), "folders are separate");

        const std::string longest(HeatTreatFurnace::Storage::MAX_FILE_NAME, 'x');
        Check(gFiles.Write(FOLDER, longest.c_str(), "x") && Has(FOLDER, longest.c_str()), "longest name");
        Check(!gFiles.Write(FOLDER, (longest + "x").c_str(), "x"), "name that's too long");

        for (const char* name : {"a.json", "b.json", "empty", longest.c_str()})
        {
            Check(gFiles.Remove(FOLDER, name), "remove");
        }

        // More files than fit in a list: it keeps the first ones by name
        constexpr int EXTRA = 3;
        const int count = static_cast<int>(HeatTreatFurnace::Storage::MAX_FILES) + EXTRA;
        for (int i = count; i > 0; --i)
        {
            Check(gFiles.Write(Folder::Logs, std::to_string(1000 + i).c_str(), "x"), "write many");
        }
        gFiles.List(Folder::Logs, gList);
        Check(gList.full() && gList.front().name == "1001" && gList.back().name == std::to_string(1000 + count - EXTRA).c_str(), "list many");
        for (int i = 1; i <= count; ++i)
        {
            gFiles.Remove(Folder::Logs, std::to_string(1000 + i).c_str());
        }

        // Fill it up. The old file must survive a write that doesn't fit
        const auto before = gFiles.GetSpace();
        Check(before.total == 0xC0000U && before.free > 0U && before.free < before.total, "space");
        gText.assign(gText.capacity(), 'f');
        Check(gFiles.Write(Folder::State, "kept", "kept"), "write before filling up");
        while (gFiles.Append(Folder::Logs, "full", gText))
        {
        }
        while (gFiles.Append(Folder::Logs, "full", "a little at a time, until there is no room for a large file"))
        {
        }
        Check(gFiles.GetSpace().free < 32768U, "fills up");
        Check(!gFiles.Write(Folder::State, "kept", gText), "write when full");
        Check(gFiles.Read(Folder::State, "kept", 0U, gText) && gText == "kept", "old file kept when full");
        Check(gFiles.Remove(Folder::Logs, "full") && gFiles.Remove(Folder::State, "kept"), "remove when full");
        Check(gFiles.GetSpace().free + 16384U >= before.free, "space comes back");
    }

    /// The number a file was written with, or -1 if it's missing or broken
    int ReadReplaced()
    {
        if (!gFiles.Read(Folder::State, REPLACED, 0U, gText) || gText.size() < LINE || gText.size() % LINE != 0U)
        {
            return -1;
        }
        const std::string first(gText.data(), LINE);
        const int number = std::atoi(first.c_str());
        for (std::size_t i = 0U; i < gText.size(); i += LINE)
        {
            if (first.compare(0U, LINE, gText.data() + i, LINE) != 0)
            {
                return -1;
            }
        }
        const std::size_t lines = 1U + (static_cast<std::size_t>(number) * 37U) % 700U;
        return gText.size() == lines * LINE ? number : -1;
    }

    /// How many lines were added, or -1 if any is missing or broken
    int ReadAppended()
    {
        const std::uint32_t size = gFiles.GetSize(Folder::Logs, APPENDED).value_or(0U);
        etl::string<LINE> line;
        for (std::uint32_t at = 0U; at < size; at += LINE)
        {
            if (!gFiles.Read(Folder::Logs, APPENDED, at, line) || std::atoi(line.c_str()) != static_cast<int>(at / LINE) + 1)
            {
                return -1;
            }
        }
        return size % LINE == 0U ? static_cast<int>(size / LINE) : -1;
    }

    /// Wait until it has left the serial port, so that run.sh sees everything said before the power went
    void Say(const char* aWhat, int aNumber)
    {
        std::printf("%s %d\n", aWhat, aNumber);
        std::fflush(stdout);
        esp_rom_output_tx_wait_idle(0);
    }
}

extern "C" void app_main()
{
    if (!gFiles.Mount())
    {
        std::printf("FAIL mount\n");
        return;
    }
    if (!gFiles.GetSize(Folder::State, REPLACED))
    {
        CheckSsr();
        CheckStore();
        std::printf("CHECKED failures=%d\n", gFailures);
        Check(gFiles.Write(Folder::State, REPLACED, "0000000\n"), "first write");
    }

    bool hasTemporary = false;
    for (const Folder folder : {Folder::Profiles, Folder::Logs, Folder::State})
    {
        hasTemporary = hasTemporary || Has(folder, "replaced.json.tmp") || gFiles.GetSize(folder, "replaced.json.tmp").has_value();
    }
    Check(!hasTemporary, "temporary file left behind");

    int replaced = ReadReplaced();
    int appended = ReadAppended();
    Say("STACK-LEFT", static_cast<int>(uxTaskGetStackHighWaterMark(nullptr)));
    Say("FOUND-REPLACED", replaced);
    Say("FOUND-APPENDED", appended);
    while (replaced >= 0 && appended >= 0)
    {
        ++replaced;
        char line[16];
        std::snprintf(line, sizeof(line), "%07d\n", replaced);
        gText.clear();
        for (std::size_t i = 0U; i < 1U + (static_cast<std::size_t>(replaced) * 37U) % 700U; ++i)
        {
            gText += line;
        }
        Check(gFiles.Write(Folder::State, REPLACED, gText), "replace in the loop");
        Say("REPLACED", replaced);

        ++appended;
        std::snprintf(line, sizeof(line), "%07d\n", appended);
        Check(gFiles.Append(Folder::Logs, APPENDED, line), "append in the loop");
        Say("APPENDED", appended);
    }
}
