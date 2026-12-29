#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>

#include "../Communication/mocks/MockTransport.hpp"
#include "../Control/FakeFurnace.hpp"
#include "../Storage/MemoryFileStore.hpp"
#include "App/FurnaceApp.hpp"
#include "Communication/SnapshotConverter.hpp"
#include "Panel/PanelText.hpp"
#include "mocks/LogBackend.hpp"

#include <memory>
#include <random>
#include <set>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using namespace Panel;
    using trompeloeil::_;

    namespace
    {
        struct FakeSystemInfo : Communication::ISystemInfo
        {
            void WriteJson(etl::istring& aJson) override { aJson = "{}"; }
            [[nodiscard]] const char* GetVersion() const override { return "test"; }
        };

        constexpr PanelEvents KNOB{0U, 0U, true, false, false};
        constexpr PanelEvents START{0U, 0U, false, true, false};
        constexpr PanelEvents STOP{0U, 0U, false, false, true};

        constexpr PanelEvents Right(std::uint32_t aClicks) { return {aClicks, 0U, false, false, false}; }
        constexpr PanelEvents Left(std::uint32_t aClicks) { return {0U, aClicks, false, false, false}; }

        /// Someone standing at the furnace
        struct Stand
        {
            MockLogBackend backend{Log::LogLevel::None};
            std::unique_ptr<trompeloeil::expectation> allowLog = NAMED_ALLOW_CALL(backend, WriteLog(_, _, _));
            Log::LogService logger{&backend};
            MemoryFileStore files;
            FakeFurnace furnace;
            MockTransport transport;
            FakeSystemInfo systemInfo;
            etl::circular_buffer<Storage::HistoryPoint, 100> history;
            std::unique_ptr<App::FurnaceApp> app;
            std::unique_ptr<ControlLoop> loop;
            Millis now{0};
            PanelScreen screen;
            std::string seen; ///< When Shows last failed

            explicit Stand(const char* somePreferences = "", bool anIsOn = true)
            {
                files.files[{Storage::Folder::Profiles, "Anneal.json"}] =
                    R"({"unit":"C","segments":[{"target":650,"ramp_time":{"hours":1,"minutes":30},"dwell_time":{"minutes":15}},{"target":800,"ramp_time":{"minutes":30},"dwell_time":{"minutes":30}},{"target":650,"ramp_time":{"hours":5},"dwell_time":{}}]})";
                files.files[{Storage::Folder::Profiles, "Broken.json"}] = "{}";
                files.files[{Storage::Folder::Profiles, "Short.json"}] =
                    R"({"unit":"C","segments":[{"target":60,"ramp_time":{"minutes":5},"dwell_time":{}},{"target":40,"ramp_time":{"minutes":3},"dwell_time":{}}]})";
                files.files[{Storage::Folder::State, "config.conf"}] = somePreferences;
                app = std::make_unique<App::FurnaceApp>(App::FurnaceApp::Platform{files, history, 10s, transport, systemInfo, logger, nullptr});
                app->Load();
                const ControlSettings settings = app->GetControlSettings();
                loop = std::make_unique<ControlLoop>(furnace, app->GetMailbox(), settings.config, settings.pid);
                app->Restore(*loop);
                Wait(300ms);
                if (anIsOn)
                {
                    furnace.PressOn();
                    Wait(300ms);
                }
            }

            void Wait(Millis aTime)
            {
                for (Millis time{0}; time < aTime; time += 100ms)
                {
                    loop->Cycle(100ms);
                    now += 100ms;
                    app->Update(now);
                    app->GetPanel().Update(now);
                    furnace.Advance(100ms);
                }
            }

            void Send(const PanelEvents& someEvents)
            {
                app->GetPanel().Handle(someEvents, now);
                Wait(600ms);
            }

            void Press() { Send(KNOB); }
            void Start() { Send(START); }
            void Stop() { Send(STOP); }
            void Turn(int aClicks)
            {
                for (int i = 0; i < std::abs(aClicks); ++i)
                {
                    Send(aClicks > 0 ? Right(1U) : Left(1U));
                }
            }

            std::string See()
            {
                app->GetPanel().Draw(screen);
                CHECK_MESSAGE(!screen.IsCutOff(), screen.GetText().data());
                return std::string(screen.GetText().begin(), screen.GetText().end());
            }

            [[nodiscard]] bool Shows(const char* aText)
            {
                const std::string text = See();
                const bool isShown = text.find(aText) != std::string::npos;
                if (!isShown)
                {
                    seen = text;
                }
                return isShown;
            }

            /// The line of the menu that's selected, found by its solid bar
            [[nodiscard]] int GetRow()
            {
                (void)See();
                for (std::uint32_t row = 0; row < 4U; ++row)
                {
                    if (screen.IsOn(1U, 16U + row * 12U))
                    {
                        return static_cast<int>(row);
                    }
                }
                return -1;
            }

            void Load(int aRow = 0)
            {
                Press();
                while (See().find("LOAD A PROFILE") != 0)
                {
                    // Choose start point comes first if one is loaded
                    if (GetState() != State::Off && GetState() != State::ProfileEmpty && GetState() != State::ManualIdle)
                    {
                        Turn(1);
                    }
                    Press();
                }
                Turn(aRow);
                Press();
            }

            [[nodiscard]] Snapshot Get() { return app->GetMailbox().GetSnapshot(); }
            [[nodiscard]] State GetState() { return Get().state; }
        };

        /// A run or hold has begun and hasn't been stopped. The lid pauses it, and it carries on by itself
        bool IsActive(State aState)
        {
            return aState == State::ProfileChecking || aState == State::ProfileRunning || aState == State::ProfilePaused ||
                   aState == State::ManualChecking || aState == State::ManualHolding || aState == State::ManualPaused;
        }
    }

    TEST_SUITE("FrontPanel")
    {
        TEST_CASE("Load a profile and run it with two presses of START")
        {
            Stand stand;
            CHECK_MESSAGE(stand.Shows("OFF"), stand.seen);
            CHECK_MESSAGE(stand.Shows("MENU"), stand.seen);
            stand.Load();
            CHECK(stand.GetState() == State::ProfileReady);
            CHECK_MESSAGE(stand.Shows("READY"), stand.seen);
            CHECK_MESSAGE(stand.Shows("7h 45m"), stand.seen);
            CHECK_MESSAGE(stand.Shows("Anneal"), stand.seen);

            stand.Start();
            CHECK_MESSAGE(stand.Shows("START PROFILE?"), stand.seen);
            CHECK_MESSAGE(stand.Shows("Already near 20°C"), stand.seen);
            CHECK_MESSAGE(stand.Shows("7h 45m left to run"), stand.seen);
            CHECK(stand.GetState() == State::ProfileReady);
            stand.Start();
            stand.Wait(5s);
            CHECK(stand.GetState() == State::ProfileRunning);
            CHECK_MESSAGE(stand.Shows("HEATING"), stand.seen);
            CHECK_MESSAGE(stand.Shows("step 1/3"), stand.seen);

            stand.Stop();
            CHECK(stand.GetState() == State::ProfileStopped);
            CHECK_MESSAGE(stand.Shows("STOPPED"), stand.seen);
            CHECK_MESSAGE(stand.Shows("START to resume"), stand.seen);
        }

        TEST_CASE("The knob says no to a question")
        {
            Stand stand;
            stand.Load();
            stand.Start();
            stand.Press();
            CHECK_MESSAGE(stand.Shows("READY"), stand.seen);
            stand.Wait(2s);
            CHECK(stand.GetState() == State::ProfileReady);
        }

        TEST_CASE("A double press of START doesn't start the heat")
        {
            Stand stand;
            stand.Load();
            stand.app->GetPanel().Handle(START, stand.now);
            stand.app->GetPanel().Handle(START, stand.now + 200ms);
            stand.Wait(1s);
            CHECK(stand.GetState() == State::ProfileReady);
            CHECK_MESSAGE(stand.Shows("START PROFILE?"), stand.seen);
        }

        TEST_CASE("Turning the knob opens the menu, with the start point first")
        {
            Stand stand;
            stand.Load();
            stand.Turn(1);
            CHECK_MESSAGE(stand.Shows("MENU"), stand.seen);
            CHECK_MESSAGE(stand.Shows("Choose start point"), stand.seen);
            CHECK(stand.GetRow() == 0);
            stand.Turn(100); // Past the end
            stand.Press();
            CHECK_MESSAGE(stand.Shows("READY"), stand.seen);
        }

        TEST_CASE("Choose where to start")
        {
            Stand stand;
            stand.Load();
            stand.Press();
            stand.Press();
            CHECK_MESSAGE(stand.Shows("Start at 0m"), stand.seen);
            stand.Turn(21);
            CHECK_MESSAGE(stand.Shows("Start at 1h 45m"), stand.seen);
            CHECK_MESSAGE(stand.Shows("650°C, heating"), stand.seen);
            CHECK_MESSAGE(stand.Shows("2/3"), stand.seen);
            stand.Turn(-1);
            CHECK_MESSAGE(stand.Shows("Start at 1h 40m"), stand.seen);
            CHECK_MESSAGE(stand.Shows("650°C, dwell"), stand.seen);

            SUBCASE("Set it, then start")
            {
                stand.Press();
                CHECK_MESSAGE(stand.Shows("From 1h 40m, 650°C"), stand.seen);
                CHECK(stand.GetState() == State::ProfileReady);
                stand.Start();
                CHECK_MESSAGE(stand.Shows("START FROM 1h 40m?"), stand.seen);
                CHECK_MESSAGE(stand.Shows("Heats to 650°C"), stand.seen);
                stand.Start();
            }
            SUBCASE("Start from the graph")
            {
                stand.Start();
                CHECK_MESSAGE(stand.Shows("START FROM 1h 40m?"), stand.seen);
                stand.Start();
            }
            stand.Wait(5s);
            CHECK(stand.GetState() == State::ProfileRunning);
            CHECK(stand.Get().segment == 1U);
            CHECK(stand.Get().profileElapsed >= 100min);
            CHECK_MESSAGE(stand.Shows("CATCHING UP"), stand.seen);
        }

        TEST_CASE("Jump while running")
        {
            Stand stand;
            stand.Load();
            stand.Start();
            stand.Start();
            stand.Wait(5s);
            stand.Turn(1);
            CHECK_MESSAGE(stand.Shows("Jump to a point"), stand.seen);
            stand.Press();
            stand.Turn(27);
            CHECK_MESSAGE(stand.Shows("Jump to 2h 15m"), stand.seen);
            CHECK(stand.Get().profileElapsed < 1h); // Looking changes nothing

            SUBCASE("Confirm with START")
            {
                stand.Press();
                CHECK_MESSAGE(stand.Shows("JUMP TO HERE?"), stand.seen);
                CHECK_MESSAGE(stand.Shows("Heats to 800°C"), stand.seen);
                stand.Start();
                CHECK(stand.Get().profileElapsed >= 135min);
            }
            SUBCASE("Change of mind")
            {
                stand.Press();
                stand.Press();
                CHECK(stand.Get().profileElapsed < 1h);
            }
            CHECK(stand.GetState() == State::ProfileRunning);
        }

        TEST_CASE("A jump that's refused doesn't start from the old place")
        {
            Stand stand;
            stand.Load(1); // Broken, so nothing is loaded
            CHECK_MESSAGE(stand.Shows("NOT LOADED"), stand.seen);
            stand.Press();
            stand.Load(2);
            stand.Press();
            stand.Press();
            stand.Turn(3);
            stand.Start();
            stand.app->GetPanel().Handle(START, stand.now);
            // The web page loads another profile just before the jump gets there
            Reply reply;
            reply.ticket = FrontPanel::TICKET;
            reply.result = Result::InvalidPosition;
            stand.app->GetPanel().OnReply(reply);
            stand.Wait(5s);
            CHECK(stand.GetState() == State::ProfileReady);
        }

        TEST_CASE("A profile that can't be loaded leaves the loaded one as it was")
        {
            Stand stand;
            stand.Load();
            stand.Load(1);
            CHECK_MESSAGE(stand.Shows("NOT LOADED"), stand.seen);
            stand.Press();
            CHECK_MESSAGE(stand.Shows("Anneal"), stand.seen);
            stand.Press();
            stand.Press();
            stand.Turn(21);
            CHECK_MESSAGE(stand.Shows("650°C, heating"), stand.seen);
        }

        TEST_CASE("A short profile moves in small steps")
        {
            Stand stand;
            stand.Load(2);
            stand.Press();
            stand.Press();
            stand.Turn(3);
            CHECK_MESSAGE(stand.Shows("Start at 0m 15s"), stand.seen);
            stand.app->GetPanel().Handle(Right(5000U), stand.now + 10s);
            CHECK_MESSAGE(stand.Shows("Start at 7m 59s"), stand.seen); // The end itself isn't a place to start from
        }

        TEST_CASE("Turning the knob quickly moves further")
        {
            Stand stand;
            stand.Load();
            stand.Press();
            stand.Press();
            stand.Turn(1);
            CHECK_MESSAGE(stand.Shows("Start at 5m"), stand.seen);
            stand.app->GetPanel().Handle(Right(1U), stand.now + 1000ms);
            stand.app->GetPanel().Handle(Right(1U), stand.now + 1030ms);
            CHECK_MESSAGE(stand.Shows("Start at 35m"), stand.seen);
            stand.app->GetPanel().Handle(Right(3U), stand.now + 1100ms);
            CHECK_MESSAGE(stand.Shows("Start at 1h 50m"), stand.seen);
        }

        TEST_CASE("Hold a temperature")
        {
            Stand stand;
            stand.Press();
            stand.Turn(1);
            stand.Press();
            CHECK_MESSAGE(stand.Shows("HOLD A TEMPERATURE"), stand.seen);
            stand.Turn(4);
            CHECK_MESSAGE(stand.Shows("120"), stand.seen);
            stand.Start();
            CHECK_MESSAGE(stand.Shows("HOLD 120°C?"), stand.seen);
            CHECK(stand.GetState() == State::Off);
            stand.Start();
            stand.Wait(5s);
            REQUIRE(stand.GetState() == State::ManualHolding);
            CHECK(stand.Get().targetTemp == doctest::Approx(120));

            stand.Press();
            CHECK_MESSAGE(stand.Shows("Change temperature"), stand.seen);
            stand.Press();
            CHECK_MESSAGE(stand.Shows("120"), stand.seen);
            stand.Turn(-2);
            stand.Start();
            stand.Start();
            CHECK(stand.Get().targetTemp == doctest::Approx(110));
            stand.Stop();
            CHECK(stand.GetState() == State::ManualIdle);
            CHECK_MESSAGE(stand.Shows("MANUAL"), stand.seen);
        }

        TEST_CASE("Temperatures in Fahrenheit, for a kiln")
        {
            Stand stand("Panel_Unit = 1\nEquipment_Type = 1\n", false);
            CHECK_MESSAGE(stand.Shows("68\n°F"), stand.seen);
            CHECK_MESSAGE(stand.Shows("kiln to heat"), stand.seen);
            stand.furnace.PressOn();
            stand.Wait(300ms);
            stand.Press();
            stand.Turn(1);
            stand.Press();
            stand.Turn(2);
            stand.Start();
            CHECK_MESSAGE(stand.Shows("HOLD 210°F?"), stand.seen);
            stand.Start();
            stand.Wait(1s);
            CHECK(stand.Get().targetTemp == doctest::Approx(98.889));
            // Never past the limits, which are 20 to 1200 degrees C
            stand.Press();
            stand.Press();
            stand.app->GetPanel().Handle(Right(5000U), stand.now);
            CHECK_MESSAGE(stand.Shows("2192"), stand.seen);
            stand.app->GetPanel().Handle(Left(5000U), stand.now);
            CHECK_MESSAGE(stand.Shows("68"), stand.seen);
        }

        TEST_CASE("START says why it can't")
        {
            Stand stand("", false);
            CHECK_MESSAGE(stand.Shows("MAIN POWER IS OFF"), stand.seen);
            stand.Start();
            CHECK_MESSAGE(stand.Shows("NOT STARTED"), stand.seen);
            CHECK_MESSAGE(stand.Shows("Press ON at the"), stand.seen);
            stand.Press();
            stand.furnace.PressOn();
            stand.Wait(300ms);
            stand.Start();
            CHECK_MESSAGE(stand.Shows("Load a profile"), stand.seen);
            stand.Press();
            stand.Load();
            stand.furnace.readings.isLidClosed = false;
            stand.Wait(300ms);
            CHECK_MESSAGE(stand.Shows("LID IS OPEN"), stand.seen);
            stand.Start();
            CHECK_MESSAGE(stand.Shows("The lid is open."), stand.seen);
        }

        TEST_CASE("It goes back to the main screen by itself")
        {
            Stand stand;
            stand.Load();
            for (int view = 0; view < 3; ++view)
            {
                view == 2 ? stand.Start() : stand.Press();
                if (view == 1)
                {
                    stand.Press();
                    stand.Turn(5);
                }
                stand.Wait(29s);
                CHECK_FALSE(stand.Shows("READY"));
                stand.Wait(1s);
                CHECK_MESSAGE(stand.Shows("READY"), stand.seen);
            }
            CHECK_MESSAGE(stand.Shows("Anneal"), stand.seen); // The point that wasn't set is dropped
            stand.Start();
            CHECK_MESSAGE(stand.Shows("START PROFILE?"), stand.seen);
            CHECK(stand.GetState() == State::ProfileReady);
        }

        TEST_CASE("The time before it goes back can be changed")
        {
            Stand stand("Panel_Timeout = 5\n");
            stand.Press();
            stand.Wait(4s);
            CHECK_FALSE(stand.Shows("OFF"));
            stand.Wait(1s);
            CHECK_MESSAGE(stand.Shows("OFF"), stand.seen);
        }

        TEST_CASE("The knob only brightens a dimmed screen")
        {
            Stand stand;
            CHECK_FALSE(stand.app->GetPanel().IsDimmed());
            stand.Wait(10min);
            CHECK(stand.app->GetPanel().IsDimmed());
            stand.Press();
            CHECK_FALSE(stand.app->GetPanel().IsDimmed());
            CHECK_MESSAGE(stand.Shows("OFF"), stand.seen);
            stand.Press();
            CHECK_MESSAGE(stand.Shows("Load a profile"), stand.seen);
        }

        TEST_CASE("STOP works from a dimmed screen and from any view")
        {
            Stand stand;
            stand.Load();
            stand.Start();
            stand.Start();
            stand.Wait(11min);
            REQUIRE(stand.app->GetPanel().IsDimmed());
            stand.Stop();
            CHECK(stand.GetState() == State::ProfileStopped);
            stand.Start();
            stand.Start();
            stand.Wait(3s);
            REQUIRE(stand.GetState() == State::ProfileRunning);
            stand.Press();
            stand.Press();
            stand.Turn(2);
            stand.Stop();
            CHECK(stand.GetState() == State::ProfileStopped);
            CHECK_MESSAGE(stand.Shows("STOPPED"), stand.seen);
        }

        TEST_CASE("STOP is kept until there's room for it")
        {
            Stand stand;
            stand.Load();
            stand.Start();
            stand.Start();
            stand.Wait(5s);
            REQUIRE(stand.GetState() == State::ProfileRunning);
            Command command;
            command.id = CommandId::SelectProfile;
            while (stand.app->GetMailbox().Submit(command))
            {
            }
            stand.app->GetPanel().Handle(STOP, stand.now);
            stand.Wait(500ms);
            CHECK(stand.GetState() == State::ProfileStopped);
        }

        TEST_CASE("STOP cancels a start that's on its way")
        {
            Stand stand;
            stand.Load();
            stand.Press();
            stand.Press();
            stand.Turn(4);
            stand.Start();
            stand.app->GetPanel().Handle(START, stand.now);
            stand.app->GetPanel().Handle(STOP, stand.now);
            stand.Wait(5s);
            CHECK(stand.GetState() == State::ProfileReady);
        }

        TEST_CASE("A question is dropped when the web page changes what it's about")
        {
            Stand stand;
            stand.Load();
            stand.Start();
            REQUIRE(stand.Shows("START PROFILE?"));
            Command clear;
            clear.ticket = 99U;
            clear.id = CommandId::Clear;
            REQUIRE(stand.app->GetMailbox().Submit(clear));
            stand.Wait(300ms);
            CHECK_MESSAGE(stand.Shows("PROFILE"), stand.seen);
            CHECK_FALSE(stand.Shows("START PROFILE?"));
            stand.Start();
            stand.Start();
            stand.Wait(3s);
            CHECK(stand.GetState() == State::ProfileEmpty);
        }

        TEST_CASE("Change the mode")
        {
            Stand stand;
            stand.Load();
            stand.Start();
            stand.Start();
            stand.Wait(3s);
            stand.Press();
            stand.Turn(1);
            stand.Press();
            CHECK_MESSAGE(stand.Shows("MODE"), stand.seen);
            CHECK(stand.GetRow() == 1); // Where it is now
            stand.Turn(-1);
            stand.Press();
            CHECK(stand.GetState() == State::Off);
            stand.Start();
            CHECK_MESSAGE(stand.Shows("Choose Profile or"), stand.seen);
        }

        TEST_CASE("Clear a fault")
        {
            Stand stand;
            stand.Press();
            stand.furnace.readings.caseTemp = 200.0F;
            stand.Wait(1s);
            REQUIRE(stand.GetState() == State::Fault);
            CHECK_MESSAGE(stand.Shows("FAULT 103"), stand.seen);
            CHECK_MESSAGE(stand.Shows("Case too hot"), stand.seen);
            stand.Start();
            CHECK_MESSAGE(stand.Shows("Fix the fault, then"), stand.seen);
            stand.Press();
            stand.Press();
            CHECK_MESSAGE(stand.Shows("Clear fault"), stand.seen);
            stand.Press();
            CHECK_MESSAGE(stand.Shows("Error 103 is still"), stand.seen);
            stand.furnace.readings.caseTemp = 25.0F;
            stand.Wait(1s);
            stand.Press();
            stand.Press();
            stand.Press();
            CHECK(stand.GetState() == State::Off);
            CHECK_MESSAGE(stand.Shows("MAIN POWER IS OFF"), stand.seen); // The fault switched it off
        }

        TEST_CASE("Every fault fits on the screen, whatever the equipment is called")
        {
            for (const char* name : {"furnace", "kiln"})
            {
                for (int number = 100; number < 700; ++number)
                {
                    const auto code = static_cast<FaultCode>(number);
                    if (std::string(Control::ToText(code)) == "Unknown")
                    {
                        CHECK(std::string(ToShortText(code)) == "Unknown fault");
                        continue;
                    }
                    CHECK(std::string(ToShortText(code)) != "Unknown fault");
                    const bool isSensor = code == FaultCode::KilnThermocouple || code == FaultCode::CaseThermocouple;
                    etl::string<100> text;
                    Text::AppendFor(text, ToShortText(code), std::string(name) == "kiln" ? Text::Equipment::Kiln : Text::Equipment::Furnace);
                    text.append(isSensor ? ": shorted to the supply" : "");
                    PanelScreen screen;
                    screen.Clear();
                    const std::uint32_t lines = WriteLines(screen, 18U, etl::string_view(text));
                    CAPTURE(number);
                    CHECK_FALSE(screen.IsCutOff());
                    CHECK(lines <= (Communication::IsPowerStuck(code) ? 2U : 4U));
                }
            }
        }

        TEST_CASE("Random use never cuts off text, ignores STOP, or starts the heat without two presses of START")
        {
            std::mt19937 random(7);
            std::set<std::string> titles;
            for (const char* preferences : {"", "Panel_Unit = 1\nEquipment_Type = 2\n"})
            {
                Stand stand(preferences);
                for (int i = 0; i < 6000; ++i)
                {
                    const State before = stand.GetState();
                    const bool wasAsked = stand.See().find("START: yes") != std::string::npos;
                    const unsigned action = random() % 24U;
                    if (action < 8U)
                    {
                        stand.Press();
                    }
                    else if (action < 15U)
                    {
                        stand.Turn(static_cast<int>(random() % 7U) - 3);
                    }
                    else if (action < 21U)
                    {
                        stand.Start();
                    }
                    else if (action == 21U)
                    {
                        stand.Stop();
                        CHECK_FALSE(stand.Get().hasTarget);
                    }
                    else if (action == 22U)
                    {
                        stand.furnace.readings.isLidClosed = !stand.furnace.readings.isLidClosed;
                        stand.Wait(500ms);
                    }
                    else
                    {
                        stand.furnace.PressOn();
                        stand.Wait(500ms);
                    }
                    const bool isStart = action >= 15U && action < 21U;
                    const State after = stand.GetState();
                    if (IsActive(after) && !IsActive(before))
                    {
                        CAPTURE(action);
                        CAPTURE(Control::ToText(before));
                        CAPTURE(Control::ToText(after));
                        CHECK(isStart);
                        CHECK(wasAsked);
                    }
                    const std::string text = stand.See();
                    titles.insert(text.substr(0, text.find('\n')));
                }
            }
            for (const char* title : {"OFF", "READY", "STOPPED", "MANUAL", "HEATING", "MODE", "MENU", "LOAD A PROFILE", "HOLD A TEMPERATURE", "JUMP TO HERE?", "LID IS OPEN", "NOT STARTED"})
            {
                CAPTURE(title);
                CHECK(titles.count(title) > 0U);
            }
        }
    }
}
