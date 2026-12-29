#include "uWebSocketsTransport.hpp"
#include <etl/string.h>
#include <iostream>
#include <cstring>
#include <memory>

namespace Simulator
{
    uWebSocketsTransport::uWebSocketsTransport(uint16_t aPort)
        : myPort(aPort)
        , myHandler(nullptr)
        , myAssetProvider(nullptr)
        , myIsRunning(false)
        , myNextClientId(1)
        , myApp(nullptr)
        , myLoop(nullptr)
        , myListenSocket(nullptr)
        , myTickCallback(nullptr)
        , myTickUserData(nullptr)
        , myTickTimer(nullptr)
    {
    }

    uWebSocketsTransport::~uWebSocketsTransport()
    {
        Stop();
        delete myApp;
    }

    void uWebSocketsTransport::Send(uint32_t aClientId, const uint8_t* aData, size_t aLen)
    {
        auto it = myClients.find(aClientId);
        if (it != myClients.end() && it->second != nullptr)
        {
            std::string_view message(reinterpret_cast<const char*>(aData), aLen);
            it->second->send(message, uWS::OpCode::BINARY);
        }
    }

    void uWebSocketsTransport::Broadcast(const uint8_t* aData, size_t aLen)
    {
        std::string_view message(reinterpret_cast<const char*>(aData), aLen);
        for (auto& [clientId, ws] : myClients)
        {
            if (ws != nullptr)
            {
                ws->send(message, uWS::OpCode::BINARY);
            }
        }
    }

    void uWebSocketsTransport::SetMessageHandler(
        HeatTreatFurnace::Communication::IMessageHandler* aHandler)
    {
        myHandler = aHandler;
    }

    void uWebSocketsTransport::SetAssetProvider(
        HeatTreatFurnace::Communication::IWebAssetProvider* aProvider)
    {
        myAssetProvider = aProvider;
    }

    bool uWebSocketsTransport::Start()
    {
        if (myIsRunning)
        {
            return true;
        }

        myLoop = uWS::Loop::get();
        myApp = new uWS::App();

        std::cout << "[Simulator] Asset provider: " << (myAssetProvider != nullptr ? "configured" : "not configured") << std::endl;

        // HTTP routes for serving static web assets
        if (myAssetProvider != nullptr)
        {
            std::cout << "[Simulator] Registering HTTP GET /* route" << std::endl;
            myApp->get("/*", [this](auto* res, auto* req) {
                auto urlView = req->getUrl();
                if (const std::optional<HttpReply> reply = myGetHandler ? myGetHandler(urlView) : std::nullopt)
                {
                    res->writeStatus(reply->status);
                    res->writeHeader("Content-Type", reply->type);
                    res->writeHeader("Cache-Control", "no-store");
                    res->end(reply->body);
                    return;
                }
                etl::string<Config::MAX_PATH_LENGTH> url(urlView.data(), urlView.size());
                
                std::cout << "[Simulator] HTTP GET " << url.c_str() << std::endl;
                
                // Get asset from provider
                auto asset = myAssetProvider->GetAsset(url.c_str());
                
                if (asset.has_value())
                {
                    std::cout << "[Simulator] Serving " << url.c_str() << " (" << asset->content.size() << " bytes, " << std::string_view(asset->mimeType.data(), asset->mimeType.size()) << ")" << std::endl;
                    res->writeHeader("Content-Type", std::string_view(asset->mimeType.data(), asset->mimeType.size()));
                    res->writeHeader("Cache-Control", "no-cache");
                    res->end(std::string_view(reinterpret_cast<const char*>(asset->content.data()), asset->content.size()));
                    myAssetProvider->ReleaseAsset(asset.value());
                }
                else
                {
                    std::cout << "[Simulator] 404 Not Found: " << url.c_str() << std::endl;
                    res->writeStatus("404 Not Found");
                    res->writeHeader("Content-Type", "text/plain");
                    res->end("Not Found");
                }
            });
        }

        PrivAddPostRoute();

        // WebSocket endpoint
        uWS::App::WebSocketBehavior<PerSocketData> behavior;
        behavior.compression = uWS::DISABLED;
        behavior.maxPayloadLength = 16 * 1024;
        behavior.idleTimeout = 120;
        behavior.maxBackpressure = 1 * 1024 * 1024;

        behavior.open = [this](WebSocket* ws) {
            auto* userData = ws->getUserData();
            userData->clientId = myNextClientId++;
            myClients[userData->clientId] = ws;
            std::cout << "[Simulator] Client " << userData->clientId << " connected" << std::endl;
        };

        behavior.message = [this](WebSocket* ws, std::string_view message, uWS::OpCode opCode) {
            if (opCode == uWS::OpCode::BINARY && myHandler != nullptr)
            {
                auto* userData = ws->getUserData();
                myHandler->HandleMessage(
                    userData->clientId,
                    reinterpret_cast<const uint8_t*>(message.data()),
                    message.size());
            }
        };

        behavior.close = [this](WebSocket* ws, int /*code*/, std::string_view /*message*/) {
            auto* userData = ws->getUserData();
            std::cout << "[Simulator] Client " << userData->clientId << " disconnected" << std::endl;
            myClients.erase(userData->clientId);
        };
        myApp->ws<PerSocketData>(Config::WS_PATH, std::move(behavior));

        // Exclusive, or a second simulator could share the port and answer some of the requests
        myApp->listen(myPort, LIBUS_LISTEN_EXCLUSIVE_PORT, [this](us_listen_socket_t* listenSocket) {
            myListenSocket = listenSocket;
            if (listenSocket)
            {
                std::cout << "[Simulator] WebSocket server listening on port " << myPort << std::endl;
                myIsRunning = true;
            }
            else
            {
                std::cerr << "[Simulator] Failed to listen on port " << myPort << std::endl;
            }
        });

        return myIsRunning;
    }

    void uWebSocketsTransport::PrivAddPostRoute()
    {
        myApp->post("/*", [this](auto* res, auto* req) {
            struct Upload
            {
                std::string path;
                std::string body;
                bool isTooLarge = false;
            };

            // Browsers always send the origin with a POST, so another website can't use a visitor's browser to do this
            const std::string_view origin = req->getHeader("origin");
            const std::string_view host = req->getHeader("host");
            if (!origin.empty() && origin != "http://" + std::string(host) && origin != "https://" + std::string(host))
            {
                res->writeStatus("403 Forbidden");
                res->writeHeader("Content-Type", "application/json");
                res->end(R"({"success":false,"error":"Requests from other websites aren't allowed"})", true);
                return;
            }

            auto upload = std::make_shared<Upload>();
            upload->path = req->getUrl();
            res->onAborted([]() {});
            res->onData([this, res, upload](std::string_view aChunk, bool anIsLast) {
                upload->isTooLarge = upload->isTooLarge || upload->body.size() + aChunk.size() > Config::MAX_UPLOAD_SIZE;
                if (!upload->isTooLarge)
                {
                    upload->body.append(aChunk);
                }
                if (anIsLast)
                {
                    const HttpReply reply = upload->isTooLarge
                        ? HttpReply{"413 Payload Too Large", R"({"success":false,"error":"The file is too large"})"}
                        : (myPostHandler ? myPostHandler(upload->path, upload->body) : HttpReply{"404 Not Found", "{}"});
                    res->writeStatus(reply.status);
                    res->writeHeader("Content-Type", reply.type);
                    res->end(reply.body);
                }
            });
        });
    }

    void uWebSocketsTransport::Stop()
    {
        if (!myIsRunning)
        {
            return;
        }

        // The loop ends once nothing is left open. The app is deleted after that, not from inside its own loop
        myIsRunning = false;
        if (myTickTimer != nullptr)
        {
            us_timer_close(myTickTimer);
            myTickTimer = nullptr;
        }
        if (myListenSocket != nullptr)
        {
            us_listen_socket_close(0, myListenSocket);
            myListenSocket = nullptr;
        }

        // Closes every connection. Each one removes itself from the clients
        myApp->close();
    }

    void uWebSocketsTransport::Run()
    {
        if (myApp != nullptr && myIsRunning)
        {
            // Set up tick timer if callback is registered
            if (myTickCallback != nullptr)
            {
                myTickTimer = us_create_timer(reinterpret_cast<us_loop_t*>(myLoop), 0, sizeof(void*));
                *reinterpret_cast<uWebSocketsTransport**>(us_timer_ext(myTickTimer)) = this;

                us_timer_set(myTickTimer, [](us_timer_t* timer) {
                    auto* transport = *reinterpret_cast<uWebSocketsTransport**>(us_timer_ext(timer));
                    if (transport->myIsStopRequested)
                    {
                        transport->Stop();
                    }
                    else if (transport->myTickCallback != nullptr)
                    {
                        transport->myTickCallback(transport->myTickUserData);
                    }
                }, Config::TICK_INTERVAL_MS, Config::TICK_INTERVAL_MS);
            }

            // Run the event loop (blocking)
            myApp->run();
            std::cout << "[Simulator] WebSocket server stopped" << std::endl;
        }
    }

    void uWebSocketsTransport::SetTickCallback(TickCallback aCallback, void* aUserData)
    {
        myTickCallback = aCallback;
        myTickUserData = aUserData;
    }

    void uWebSocketsTransport::RequestStop()
    {
        myIsStopRequested = true;
    }
} // namespace Simulator
