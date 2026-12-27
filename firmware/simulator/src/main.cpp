#include "SimulatorConfig.hpp"
#include "SimulationRunner.hpp"
#include "SimulatorFileStore.hpp"
#include "SimulatorSystemInfo.hpp"
#include "FilesystemAssetProvider.hpp"
#include "uWebSocketsTransport.hpp"

#include "App/FurnaceApp.hpp"
#include "Log/LogService.hpp"
#include "Log/ConsoleLogBackend.hpp"

#include <etl/string.h>
#include <algorithm>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <chrono>
#include <csignal>
#include <cstring>
#include <cstdlib>

namespace
{
    volatile std::sig_atomic_t gIsStopRequested = 0;

    void SignalHandler(int /*signal*/)
    {
        gIsStopRequested = 1;
    }

    using Clock = std::chrono::steady_clock;

    struct TickContext
    {
        Simulator::SimulationRunner* runner;
        HeatTreatFurnace::App::FurnaceApp* app;
        Simulator::uWebSocketsTransport* transport;
        Clock::time_point lastBroadcast;
        std::optional<Clock::time_point> rebootTime;
    };

    void OnTick(void* aUserData)
    {
        auto* ctx = static_cast<TickContext*>(aUserData);

        ctx->runner->Tick();
        ctx->app->Update(ctx->runner->GetTimeMs());

        const auto now = Clock::now();
        if (gIsStopRequested != 0 || (ctx->rebootTime && now >= *ctx->rebootTime))
        {
            ctx->transport->RequestStop();
        }

        // Broadcast state periodically
        auto sinceLastBroadcast = std::chrono::duration_cast<std::chrono::milliseconds>(now - ctx->lastBroadcast);
        if (sinceLastBroadcast.count() >= Simulator::Config::STATE_BROADCAST_INTERVAL_MS &&
            ctx->transport->GetClientCount() > 0)
        {
            ctx->app->GetMessageHandler().BroadcastState();
            ctx->lastBroadcast = now;
        }
    }

    Simulator::uWebSocketsTransport::HttpReply Refuse(std::string_view aStatus, std::string_view aReason)
    {
        return {aStatus, R"({"success":false,"error":")" + std::string(aReason) + "\"}"};
    }

    Simulator::uWebSocketsTransport::HttpReply HandlePost(TickContext& aContext, std::string_view aPath, std::string_view aBody)
    {
        constexpr char IMAGE_MAGIC = '\xE9'; // First byte of every ESP32 firmware image

        if (aPath == "/api/stop")
        {
            return aContext.app->Stop() ? Simulator::uWebSocketsTransport::HttpReply{"200 OK", R"({"success":true})"}
                                        : Refuse("503 Service Unavailable", "Too many commands are waiting; try again");
        }
        if (aPath != "/update-firmware")
        {
            return Refuse("404 Not Found", "Not found");
        }

        const etl::string_view refusal = aContext.app->GetUpdateRefusal();
        if (!refusal.empty())
        {
            return Refuse("409 Conflict", {refusal.data(), refusal.size()});
        }
        if (aBody.empty() || aBody.front() != IMAGE_MAGIC)
        {
            return Refuse("400 Bad Request", "This isn't an ESP32 firmware file");
        }

        std::cout << "[Simulator] Rebooting, as after a firmware update" << std::endl;
        aContext.rebootTime = Clock::now() + Simulator::Config::REBOOT_DELAY;
        return {"200 OK", R"({"success":true,"message":"Update successful. The furnace is rebooting"})"};
    }

    struct Hardware
    {
        uint16_t port;
        Simulator::SimulatorFileStore& files;
        Simulator::SimulatorSystemInfo& systemInfo;
        Simulator::SimulationRunner& runner;
        Simulator::FilesystemAssetProvider& assetProvider;
        HeatTreatFurnace::Log::LogService& logger;
    };

    enum class Outcome
    {
        Stopped,
        Rebooted,
        Failed
    };

    /// Run the firmware from power-up until a firmware update reboots it or the simulator stops
    Outcome Boot(const Hardware& aHardware)
    {
        namespace App = HeatTreatFurnace::App;
        Simulator::SimulationRunner& runner = aHardware.runner;
        Simulator::uWebSocketsTransport transport(aHardware.port);
        if (aHardware.assetProvider.IsValid())
        {
            transport.SetAssetProvider(&aHardware.assetProvider);
        }

        // Everything outside the control loop, as on the ESP32
        const auto history = std::make_unique<etl::circular_buffer<HeatTreatFurnace::Storage::HistoryPoint, Simulator::Config::HISTORY_POINTS>>();
        const auto app = std::make_unique<App::FurnaceApp>(App::FurnaceApp::Platform{
            aHardware.files, *history, Simulator::Config::HISTORY_INTERVAL, transport, aHardware.systemInfo, aHardware.logger, &runner});
        app->Load();

        // Run the firmware's control loop against a simulated furnace. Simulated time may have run ahead before a restart
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch());
        runner.Start(app->GetMailbox(), app->GetControlSettings(), std::max<int64_t>(now.count(), app->GetLatestTimeMs()));
        app->Restore(runner.GetLoop());

        TickContext context{&runner, app.get(), &transport, Clock::now(), std::nullopt};
        transport.SetMessageHandler(&app->GetMessageHandler());
        transport.SetPostHandler([&context](std::string_view aPath, std::string_view aBody) { return HandlePost(context, aPath, aBody); });
        transport.SetTickCallback(OnTick, &context);

        if (!transport.Start())
        {
            return Outcome::Failed;
        }

        // Blocks until RequestStop is called
        transport.Run();
        app->Flush();

        return (context.rebootTime && gIsStopRequested == 0) ? Outcome::Rebooted : Outcome::Stopped;
    }
}

int main(int argc, char* argv[])
{
    std::cout << "=== Heat Treat Furnace Simulator ===" << std::endl;

    // Parse command line args
    uint16_t port = Simulator::Config::DEFAULT_PORT;
    etl::string<Simulator::Config::MAX_PATH_LENGTH> profilesDir(Simulator::Config::PROFILES_DIR);
    etl::string<Simulator::Config::MAX_PATH_LENGTH> webRoot(Simulator::Config::DEFAULT_WEB_ROOT);

    std::string dataDir;

    for (int i = 1; i < argc; i++)
    {
        if ((std::strcmp(argv[i], "-p") == 0 || std::strcmp(argv[i], "--port") == 0) && i + 1 < argc)
        {
            port = static_cast<uint16_t>(std::atoi(argv[++i]));
        }
        else if ((std::strcmp(argv[i], "-d") == 0 || std::strcmp(argv[i], "--profiles-dir") == 0) && i + 1 < argc)
        {
            profilesDir = argv[++i];
        }
        else if ((std::strcmp(argv[i], "-w") == 0 || std::strcmp(argv[i], "--web-root") == 0) && i + 1 < argc)
        {
            webRoot = argv[++i];
        }
        else if ((std::strcmp(argv[i], "-s") == 0 || std::strcmp(argv[i], "--data-dir") == 0) && i + 1 < argc)
        {
            dataDir = argv[++i];
        }
        else if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0)
        {
            std::cout << "Usage: " << argv[0] << " [options]\n"
                      << "Options:\n"
                      << "  -p, --port PORT        Server port (default: " << Simulator::Config::DEFAULT_PORT << ")\n"
                      << "  -d, --profiles-dir DIR Profiles directory (default: " << Simulator::Config::PROFILES_DIR << ")\n"
                      << "  -w, --web-root DIR     Web assets directory (default: " << Simulator::Config::DEFAULT_WEB_ROOT << ")\n"
                      << "  -s, --data-dir DIR     Keep preferences, logs, history, and faults here through a restart (default: not kept)\n"
                      << "  -h, --help             Show this help\n";
            return 0;
        }
    }

    // Set up signal handler
    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    // Initialize logging
    HeatTreatFurnace::Log::ConsoleLogBackend consoleBackend(HeatTreatFurnace::Log::LogLevel::Debug);
    HeatTreatFurnace::Log::LogService logger(&consoleBackend);

    Simulator::SimulatorFileStore files(profilesDir.c_str(), dataDir);
    Simulator::SimulatorSystemInfo systemInfo(files);
    Simulator::SimulationRunner runner;

    // Initialize web asset provider
    Simulator::FilesystemAssetProvider assetProvider(webRoot.c_str());
    if (!assetProvider.IsValid())
    {
        std::cerr << "[Simulator] Warning: Web root directory not found: " << webRoot.c_str() << std::endl;
        std::cerr << "[Simulator] HTTP asset serving will be disabled" << std::endl;
    }

    std::cout << "[Simulator] Running on http://localhost:" << port << std::endl;
    std::cout << "[Simulator] WebSocket endpoint: ws://localhost:" << port << Simulator::Config::WS_PATH << std::endl;
    std::cout << "[Simulator] Profiles directory: " << profilesDir.c_str() << std::endl;
    if (assetProvider.IsValid())
    {
        std::cout << "[Simulator] Web root: " << webRoot.c_str() << std::endl;
    }
    std::cout << "[Simulator] Press Ctrl+C to stop" << std::endl;

    const Hardware hardware{port, files, systemInfo, runner, assetProvider, logger};
    Outcome outcome = Boot(hardware);
    while (outcome == Outcome::Rebooted)
    {
        runner.RunWithoutFirmware(Simulator::Config::BOOT_TIME);
        std::this_thread::sleep_for(Simulator::Config::BOOT_TIME);
        systemInfo.OnReboot();
        outcome = Boot(hardware);
    }

    if (outcome == Outcome::Failed)
    {
        std::cerr << "[Simulator] Failed to start server" << std::endl;
        return 1;
    }

    std::cout << "[Simulator] Stopped" << std::endl;
    return 0;
}
