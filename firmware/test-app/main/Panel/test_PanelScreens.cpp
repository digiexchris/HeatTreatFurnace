#include <doctest/doctest.h>

#include "../Control/FakeFurnace.hpp"
#include "../Storage/MemoryFileStore.hpp"
#include "Panel/FrontPanel.hpp"
#include "Panel/PanelFont.hpp"
#include "Panel/PanelText.hpp"
#include "mocks/RecordingLog.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using namespace Panel;

    namespace
    {
        constexpr PanelEvents KNOB{0U, 0U, true, false, false};
        constexpr PanelEvents START{0U, 0U, false, true, false};
        constexpr PanelEvents STOP{0U, 0U, false, false, true};

        constexpr CommandSet IDLE = ToBit(CommandId::Load) | ToBit(CommandId::SelectProfile) | ToBit(CommandId::SelectManual) | ToBit(CommandId::Off);
        constexpr CommandSet LOADED = IDLE | ToBit(CommandId::Jump) | ToBit(CommandId::Start) | ToBit(CommandId::Clear);
        constexpr CommandSet RUNNING = ToBit(CommandId::Jump) | ToBit(CommandId::Stop) | ToBit(CommandId::SelectManual) | ToBit(CommandId::Off);
        constexpr CommandSet HOLDING = ToBit(CommandId::SetTemp) | ToBit(CommandId::Stop) | ToBit(CommandId::SelectManual) | ToBit(CommandId::Off);

        /// The panel on its own, with a control loop that says whatever the test wants
        struct Board
        {
            MemoryFileStore files;
            RecordingLog log;
            Mailbox mailbox;
            Storage::FurnaceClock clock{files, log.logger};
            Storage::LastRunStore lastRuns{files, clock, log.logger};
            Storage::ProfileStore profiles{files, lastRuns};
            Settings::PreferencesStore preferences{files, log.logger};
            FrontPanel panel{FrontPanel::Services{mailbox, profiles, preferences, log.logger}};
            Snapshot snapshot;
            Millis now{0};
            PanelScreen screen;

            explicit Board(const char* somePreferences = "")
            {
                files.files[{Folder::State, "config.conf"}] = somePreferences;
                preferences.Load();
                snapshot.isValid = true;
                snapshot.readings.isK2Closed = true;
                snapshot.readings.kilnTemp = 20.0F;
                snapshot.allowed = IDLE;
            }

            void AddProfiles(std::initializer_list<const char*> someNames)
            {
                for (const char* name : someNames)
                {
                    files.files[{Folder::Profiles, std::string(name) + ".json"}] =
                        R"({"unit":"C","segments":[{"target":650,"ramp_time":{"hours":1},"dwell_time":{}}]})";
                }
            }

            void Publish()
            {
                mailbox.Publish(snapshot);
                panel.Update(now);
            }

            void Show(State aState, CommandSet anAllowed, float aKilnTemp = 20.0F)
            {
                snapshot.state = aState;
                snapshot.allowed = anAllowed;
                snapshot.readings.kilnTemp = aKilnTemp;
                Publish();
            }

            /// 1 h 30 m to 650, dwell 15 m, 30 m to 800, dwell 30 m, 5 h to 650
            void Load(std::initializer_list<ControlFixture::Segment> someRows = {{650.0F, 5400, 900}, {800.0F, 1800, 1800}, {650.0F, 18000, 0}})
            {
                Furnace::Profile profile = ControlFixture::MakeProfile(someRows);
                profile.name = "Anneal.json";
                mailbox.PublishProfile(profile);
                snapshot.profileName = profile.name;
                snapshot.profileLength = Millis{0};
                for (const Furnace::ProfileSegment& segment : profile.segments)
                {
                    snapshot.profileLength += segment.rampTime + segment.dwellTime;
                }
                snapshot.segmentCount = static_cast<std::uint16_t>(profile.segments.size());
                snapshot.placeSegment = 1U;
                ++snapshot.profileNumber;
            }

            void Run(Millis aPlace, std::uint16_t aSegment, float aTarget, float aKilnTemp)
            {
                snapshot.profileElapsed = aPlace;
                snapshot.placeSegment = aSegment;
                snapshot.targetTemp = aTarget;
                snapshot.hasTarget = true;
                Show(State::ProfileRunning, RUNNING, aKilnTemp);
            }

            void Hold(float aTarget, float aKilnTemp)
            {
                snapshot.targetTemp = aTarget;
                snapshot.hasTarget = true;
                Show(State::ManualHolding, HOLDING, aKilnTemp);
            }

            void Do(const PanelEvents& someEvents)
            {
                now += 1s;
                panel.Handle(someEvents, now);
            }

            void Turn(int aClicks)
            {
                for (int i = 0; i < std::abs(aClicks); ++i)
                {
                    Do(aClicks > 0 ? PanelEvents{1U, 0U, false, false, false} : PanelEvents{0U, 1U, false, false, false});
                }
            }

            std::string See()
            {
                panel.Draw(screen);
                CHECK_FALSE(screen.IsCutOff());
                return std::string(screen.GetText().begin(), screen.GetText().end());
            }

            [[nodiscard]] std::string GetTitle()
            {
                const std::string text = See();
                return text.substr(0, text.find('\n'));
            }

            /// Turns to a menu item and chooses it
            void Choose(const char* anItem)
            {
                for (int i = 0; i < 8; ++i)
                {
                    const std::string before = See();
                    if (GetSelected() == anItem)
                    {
                        Do(KNOB);
                        return;
                    }
                    Turn(1);
                }
                FAIL("No menu item ", anItem);
            }

            [[nodiscard]] std::string GetSelected()
            {
                std::istringstream lines(See());
                std::string line;
                std::getline(lines, line); // The title
                for (std::uint32_t row = 0U; row < 4U && std::getline(lines, line); ++row)
                {
                    if (screen.IsOn(1U, 16U + row * 12U))
                    {
                        return line;
                    }
                }
                return {};
            }

            /// The next command that the panel sent. Its ID is None if there isn't one
            [[nodiscard]] Command Take()
            {
                Command command;
                Furnace::Profile profile;
                (void)mailbox.TakeCommand(command, profile);
                return command;
            }

            void Answer(Result aResult, std::uint32_t aTicket = FrontPanel::TICKET, FaultCode aCause = FaultCode::None)
            {
                Reply reply;
                reply.ticket = aTicket;
                reply.result = aResult;
                reply.cause = aCause;
                panel.OnReply(reply);
            }

            void FillMailbox()
            {
                Command command;
                command.id = CommandId::Stop;
                while (mailbox.Submit(command))
                {
                }
            }
        };

        /// As braille, which shows 2 by 4 pixels in each character
        std::string ToPicture(const PanelScreen& aScreen)
        {
            constexpr std::uint32_t DOTS[4][2] = {{0x01U, 0x08U}, {0x02U, 0x10U}, {0x04U, 0x20U}, {0x40U, 0x80U}};
            std::string picture;
            for (std::uint32_t top = 0U; top < PanelScreen::HEIGHT; top += 4U)
            {
                for (std::uint32_t left = 0U; left < PanelScreen::WIDTH; left += 2U)
                {
                    std::uint32_t dots = 0U;
                    for (std::uint32_t y = 0U; y < 4U; ++y)
                    {
                        for (std::uint32_t x = 0U; x < 2U; ++x)
                        {
                            dots |= aScreen.IsOn(left + x, top + y) ? DOTS[y][x] : 0U;
                        }
                    }
                    picture += '\xE2';
                    picture += static_cast<char>(0xA0U | (dots >> 6U));
                    picture += static_cast<char>(0x80U | (dots & 0x3FU));
                }
                picture += '\n';
            }
            return picture;
        }

        struct Scene
        {
            const char* name;
            std::function<void(Board&)> set;
            const char* preferences = "";
        };

        std::vector<Scene> MakeScenes()
        {
            return {
                {"Starting", [](Board& aBoard) { aBoard.snapshot.isValid = false; aBoard.Publish(); }},
                {"Off", [](Board& aBoard) { aBoard.Show(State::Off, IDLE, 21.4F); }},
                {"Main power off", [](Board& aBoard) { aBoard.snapshot.readings.isK2Closed = false; aBoard.Show(State::Off, IDLE, 1234.0F); }},
                {"Lid open", [](Board& aBoard) { aBoard.snapshot.isLidClosed = false; aBoard.Show(State::Off, IDLE); }},
                {"Lid open during a run", [](Board& aBoard) { aBoard.snapshot.isLidClosed = false; aBoard.Show(State::ProfilePaused, RUNNING, 567.0F); }},
                {"Paused run", [](Board& aBoard) { aBoard.Show(State::ProfilePaused, RUNNING, 567.0F); }},
                {"Testing", [](Board& aBoard) { aBoard.Show(State::ProfileChecking, RUNNING, 89.0F); }},
                {"No profile", [](Board& aBoard) { aBoard.Show(State::ProfileEmpty, IDLE); }},
                {"Ready", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileReady, LOADED); }},
                {"Ready part way", [](Board& aBoard) { aBoard.Load(); aBoard.snapshot.profileElapsed = 100min; aBoard.Show(State::ProfileReady, LOADED); }},
                {"Stopped", [](Board& aBoard) { aBoard.Load(); aBoard.snapshot.profileElapsed = 65min; aBoard.Show(State::ProfileStopped, LOADED, 471.0F); }},
                {"Stopped at the beginning", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileStopped, LOADED); }},
                {"Finished", [](Board& aBoard) { aBoard.Load(); aBoard.snapshot.profileElapsed = aBoard.snapshot.profileLength; aBoard.Show(State::ProfileCompleted, LOADED, 650.0F); }},
                {"Heating", [](Board& aBoard) { aBoard.Load(); aBoard.Run(45min, 1U, 335.0F, 330.0F); }},
                {"Dwelling", [](Board& aBoard) { aBoard.Load(); aBoard.Run(95min, 1U, 650.0F, 649.0F); }},
                {"Cooling", [](Board& aBoard) { aBoard.Load(); aBoard.Run(400min, 3U, 687.0F, 688.0F); }},
                {"Catching up", [](Board& aBoard) { aBoard.Load(); aBoard.snapshot.isWaitingForTemperature = true; aBoard.Run(45min, 1U, 335.0F, 200.0F); }},
                {"Catching up by cooling", [](Board& aBoard) { aBoard.Load(); aBoard.snapshot.isWaitingForTemperature = true; aBoard.Run(45min, 1U, 335.0F, 400.0F); }},
                {"Manual", [](Board& aBoard) { aBoard.Show(State::ManualIdle, IDLE); }},
                {"Manual, holding", [](Board& aBoard) { aBoard.Hold(120.0F, 118.0F); }},
                {"Manual, heating", [](Board& aBoard) { aBoard.Hold(120.0F, 94.0F); }},
                {"Manual, cooling", [](Board& aBoard) { aBoard.Hold(120.0F, 146.0F); }},
                {"Fahrenheit", [](Board& aBoard) { aBoard.Hold(1000.0F, 1000.0F); }, "Panel_Unit = 1\nEquipment_Type = 1\n"},
                {"Menu", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileReady, LOADED); aBoard.Do(KNOB); }},
                {"Menu, further down", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileReady, LOADED); aBoard.Do(KNOB); aBoard.Turn(3); }},
                {"Menu, at the end", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileReady, LOADED); aBoard.Do(KNOB); aBoard.Turn(6); }},
                {"Menu during a run", [](Board& aBoard) { aBoard.Load(); aBoard.Run(45min, 1U, 335.0F, 330.0F); aBoard.Do(KNOB); aBoard.Turn(1); }},
                {"Mode", [](Board& aBoard) { aBoard.Show(State::ManualIdle, IDLE); aBoard.Do(KNOB); aBoard.Choose("Mode"); }},
                {"Profiles", [](Board& aBoard) { aBoard.AddProfiles({"Anneal", "Bisque", "Cone 6", "Glaze", "Harden", "Temper"}); aBoard.Publish(); aBoard.Do(KNOB); aBoard.Choose("Load a profile"); aBoard.Turn(3); }},
                {"Profiles, at the end", [](Board& aBoard) { aBoard.AddProfiles({"Anneal", "Bisque", "Cone 6", "Glaze", "Harden", "Temper"}); aBoard.Publish(); aBoard.Do(KNOB); aBoard.Choose("Load a profile"); aBoard.Turn(9); }},
                {"No profiles", [](Board& aBoard) { aBoard.Publish(); aBoard.Do(KNOB); aBoard.Choose("Load a profile"); }},
                {"Start point", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileReady, LOADED); aBoard.Do(KNOB); aBoard.Do(KNOB); }},
                {"Start point in a dwell", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileReady, LOADED); aBoard.Do(KNOB); aBoard.Do(KNOB); aBoard.Turn(30); }},
                {"Jump to a cooling step", [](Board& aBoard) { aBoard.Load(); aBoard.Run(45min, 1U, 335.0F, 330.0F); aBoard.Do(KNOB); aBoard.Do(KNOB); aBoard.Turn(50); }},
                {"Start?", [](Board& aBoard) { aBoard.Load(); aBoard.Show(State::ProfileReady, LOADED); aBoard.Do(START); }},
                {"Start from part way?", [](Board& aBoard) { aBoard.Load(); aBoard.snapshot.profileElapsed = 100min; aBoard.Show(State::ProfileReady, LOADED, 900.0F); aBoard.Do(START); }},
                {"Jump?", [](Board& aBoard) { aBoard.Load(); aBoard.Run(45min, 1U, 335.0F, 330.0F); aBoard.Do(KNOB); aBoard.Do(KNOB); aBoard.Turn(20); aBoard.Do(START); }},
                {"Choose a temperature", [](Board& aBoard) { aBoard.Publish(); aBoard.Do(KNOB); aBoard.Choose("Hold a temperature"); }},
                {"Change the temperature", [](Board& aBoard) { aBoard.Hold(120.0F, 118.0F); aBoard.Do(KNOB); aBoard.Choose("Change temperature"); aBoard.Turn(2); }},
                {"Hold?", [](Board& aBoard) { aBoard.Publish(); aBoard.Do(KNOB); aBoard.Choose("Hold a temperature"); aBoard.Do(START); }},
                {"Name and address", [](Board& aBoard) { aBoard.panel.SetNetwork("furnace.local", "192.168.1.20", "Connected"); aBoard.Publish(); aBoard.Do(KNOB); aBoard.Choose("Name and address"); }},
                {"Refused", [](Board& aBoard) { aBoard.Publish(); aBoard.Do(START); }},
                {"Fault", [](Board& aBoard) { aBoard.snapshot.fault = FaultCode::CaseTooHot; aBoard.Show(State::Fault, ToBit(CommandId::ClearFault), 640.0F); }},
                {"Fault in a sensor", [](Board& aBoard) { aBoard.snapshot.fault = FaultCode::KilnThermocouple; aBoard.snapshot.faultRecord.readings.kilnError = SensorError::OpenCircuit; aBoard.Show(State::Fault, ToBit(CommandId::ClearFault), 640.0F); }},
                {"Fault with the power stuck on", [](Board& aBoard) { aBoard.snapshot.fault = FaultCode::KilnTooHot; aBoard.snapshot.followingFault = FaultCode::K1DidNotOpen; aBoard.Show(State::Fault, ToBit(CommandId::ClearFault), 1250.0F); }},
                {"Dimmed, moved both ways", [](Board& aBoard) { aBoard.Show(State::Off, IDLE); aBoard.now = 11min; aBoard.Publish(); }},
                {"Dimmed, moved down", [](Board& aBoard) { aBoard.Show(State::Off, IDLE); aBoard.now = 10min; aBoard.Publish(); }},
            };
        }
    }

    TEST_SUITE("Front panel screens")
    {
        // To accept a change, run this test with UPDATE_PANEL_PICTURES=1, then look at the difference in the file
        TEST_CASE("Every kind of screen looks as it did when it was last approved")
        {
            std::map<std::string, std::string> approved;
            std::ifstream input(PANEL_PICTURES);
            std::string name;
            for (std::string line; std::getline(input, line);)
            {
                if (line.rfind("== ", 0) == 0)
                {
                    name = line.substr(3);
                }
                else if (!name.empty() && !line.empty())
                {
                    approved[name] += line + "\n";
                }
            }

            const bool isUpdating = std::getenv("UPDATE_PANEL_PICTURES") != nullptr;
            std::ostringstream pictures;
            pictures << "The front panel's screens, in braille characters of 2 by 4 pixels. test_PanelScreens.cpp says how to update them\n";
            for (const Scene& scene : MakeScenes())
            {
                Board board(scene.preferences);
                scene.set(board);
                (void)board.See();
                const std::string picture = ToPicture(board.screen);
                pictures << "\n== " << scene.name << "\n" << picture;
                if (!isUpdating)
                {
                    CAPTURE(scene.name);
                    CHECK_MESSAGE(picture == approved[scene.name], "\nNow:\n", picture, "\nApproved:\n", approved[scene.name]);
                }
            }
            if (isUpdating)
            {
                std::ofstream(PANEL_PICTURES) << pictures.str();
            }
        }

        TEST_CASE("Every letter looks as it should, small and large")
        {
            for (const char letter : etl::string_view(FONT_LETTERS))
            {
                PanelScreen screen;
                screen.Clear();
                screen.Write(3U, 5U, etl::string_view(&letter, 1U));
                const Glyph& glyph = FONT.at(etl::string_view(FONT_LETTERS).find(letter));
                CAPTURE(letter);
                for (std::uint32_t y = 0U; y < 16U; ++y)
                {
                    for (std::uint32_t x = 0U; x < 16U; ++x)
                    {
                        const bool isInside = x >= 3U && x < 8U && y >= 5U && y < 13U;
                        const bool isOn = isInside && ((static_cast<std::uint32_t>(glyph.at(x - 3U)) >> (y - 5U)) & 1U) != 0U;
                        REQUIRE(screen.IsOn(x, y) == isOn);
                    }
                }

                // The middle of each large block is the same as the small pixel
                screen.Clear();
                CHECK(screen.WriteLarge(10U, 20U, etl::string_view(&letter, 1U)) == 34U);
                for (std::uint32_t y = 0U; y < 8U; ++y)
                {
                    for (std::uint32_t x = 0U; x < 5U; ++x)
                    {
                        const bool isOn = ((static_cast<std::uint32_t>(glyph.at(x)) >> y) & 1U) != 0U;
                        int count = 0;
                        for (std::uint32_t i = 0U; i < 4U; ++i)
                        {
                            count += screen.IsOn(10U + x * 4U + 1U + i % 2U, 20U + y * 4U + 1U + i / 2U) ? 1 : 0;
                        }
                        REQUIRE((count >= 2) == isOn);
                    }
                }
            }
        }

        TEST_CASE("Drawing stays on the screen, and says what was cut off")
        {
            PanelScreen screen;
            screen.Clear();
            screen.Fill(126U, 62U, 10U, 10U);
            CHECK(screen.IsOn(127U, 63U));
            CHECK_FALSE(screen.IsOn(125U, 63U));
            CHECK_FALSE(screen.IsOn(127U, 61U));
            CHECK_FALSE(screen.IsOn(128U, 63U));
            CHECK_FALSE(screen.IsOn(127U, 64U));
            CHECK(screen.GetPixels().at(1023U) == 0xC0U);
            CHECK_FALSE(screen.IsCutOff());
            screen.Fill(126U, 62U, 10U, 10U, false);
            CHECK_FALSE(screen.IsOn(127U, 63U));

            screen.Write(2U, 0U, "123456789012345678901"); // Its last pixel is the last column
            CHECK_FALSE(screen.IsCutOff());
            screen.Write(5U, 0U, "12345678901234567890H");
            CHECK(screen.IsCutOff());
            screen.Clear();
            CHECK_FALSE(screen.IsCutOff());
            CHECK(screen.GetText().empty());
            screen.Write(0U, 57U, "g"); // Goes below the line
            CHECK(screen.IsCutOff());

            screen.Clear();
            screen.Write(0U, 0U, "\xF8"); // Not in the font
            PanelScreen question;
            question.Clear();
            question.Write(0U, 0U, "?");
            CHECK(screen.GetPixels() == question.GetPixels());
        }

        TEST_CASE("Moving the picture loses only what goes past the edge")
        {
            PanelScreen screen;
            screen.Clear();
            screen.Fill(0U, 0U, 1U, 1U);
            screen.Fill(127U, 63U, 1U, 1U);
            screen.Fill(50U, 7U, 1U, 1U);
            screen.Shift(1U, 1U);
            int count = 0;
            for (std::uint32_t i = 0U; i < 128U * 64U; ++i)
            {
                count += screen.IsOn(i % 128U, i / 128U) ? 1 : 0;
            }
            CHECK(count == 2);
            CHECK(screen.IsOn(1U, 1U));
            CHECK(screen.IsOn(51U, 8U));
        }

        TEST_CASE("Times and temperatures")
        {
            const auto getTime = [](std::uint32_t someSeconds, bool aWithSeconds)
            {
                LineText text;
                AppendDuration(text, someSeconds, aWithSeconds);
                return std::string(text.c_str());
            };
            CHECK(getTime(0U, true) == "0m 00s");
            CHECK(getTime(69U, true) == "1m 09s");
            CHECK(getTime(70U, true) == "1m 10s");
            CHECK(getTime(3599U, false) == "59m");
            CHECK(getTime(3600U, true) == "1h 00m");
            CHECK(getTime(3900U, false) == "1h 05m");
            CHECK(getTime(4200U, false) == "1h 10m");
            CHECK(getTime(360000U, false) == "100h 00m");

            LineText text;
            AppendTemp(text, 20.4F, Furnace::TempUnit::Celsius);
            CHECK(text == "20\x7F" "C");
            text.clear();
            AppendTemp(text, -40.0F, Furnace::TempUnit::Fahrenheit);
            CHECK(text == "-40\x7F" "F");
            text.clear();
            AppendTemp(text, NAN, Furnace::TempUnit::Celsius);
            CHECK(text == "--\x7F" "C");
        }

        TEST_CASE("Text is broken at spaces, into lines that fit")
        {
            PanelScreen screen;
            const auto write = [&screen](std::uint32_t aTop, const char* aText)
            {
                screen.Clear();
                const std::uint32_t count = WriteLines(screen, aTop, aText);
                return std::to_string(count) + "\n" + std::string(screen.GetText().begin(), screen.GetText().end());
            };
            CHECK(write(0U, "") == "0\n");
            CHECK(write(0U, "  two   words ") == "1\ntwo words\n");
            CHECK(write(0U, "1234567890 1234567890") == "1\n1234567890 1234567890\n"); // 21 letters
            CHECK(write(0U, "1234567890 12345678901") == "2\n1234567890\n12345678901\n");
            CHECK(write(0U, "Now 20\xC2\xB0" "C") == "1\nNow 20\xC2\xB0" "C\n");
            const char* many = "aaaaaaaaaaaa aaaaaaaaaaaa aaaaaaaaaaaa";
            CHECK(write(38U, many)[0] == '3'); // The last starts at 56, and is 8 tall
            CHECK(write(39U, many)[0] == '2');
            screen.Clear();
            (void)WriteLines(screen, 20U, "| ||||||||||||||||||||| |");
            CHECK(screen.IsOn(3U, 20U)); // The font's | is in its middle column
            CHECK_FALSE(screen.IsOn(4U, 20U));
            CHECK(screen.IsOn(3U, 38U));
            CHECK_FALSE(screen.IsOn(3U, 46U));
        }
    }

    TEST_SUITE("Front panel commands")
    {
        TEST_CASE("Each menu item sends its command, and goes back to the main screen")
        {
            struct Row
            {
                const char* item;
                State state;
                CommandSet allowed;
                CommandId command;
            };
            for (const Row& row : {Row{"Clear profile", State::ProfileReady, LOADED, CommandId::Clear},
                                   Row{"Clear fault", State::Fault, ToBit(CommandId::ClearFault), CommandId::ClearFault}})
            {
                CAPTURE(row.item);
                Board board;
                board.Load();
                board.Show(row.state, row.allowed);
                const std::string main = board.See();
                board.Do(KNOB);
                board.Choose(row.item);
                const Command command = board.Take();
                CHECK(command.id == row.command);
                CHECK(command.ticket == FrontPanel::TICKET);
                CHECK(board.Take().id == CommandId::None);
                CHECK(board.See() == main);
            }
            for (const auto& mode : {std::pair{"Off", CommandId::Off}, {"Profile", CommandId::SelectProfile}, {"Manual", CommandId::SelectManual}})
            {
                CAPTURE(mode.first);
                Board board;
                board.Load();
                board.Show(State::ProfileReady, LOADED);
                board.Do(KNOB);
                board.Choose("Mode");
                board.Turn(-3);
                board.Choose(mode.first);
                CHECK(board.Take().id == mode.second);
                CHECK(board.GetTitle() == (mode.second == CommandId::SelectManual ? "HOLD A TEMPERATURE" : "READY"));
            }
            for (const char* item : {"Back", "Name and address"})
            {
                Board board;
                board.Publish();
                board.Do(KNOB);
                board.Choose(item);
                board.Do(KNOB);
                CHECK(board.Take().id == CommandId::None);
            }
        }

        TEST_CASE("The mode menu starts on the mode it's in")
        {
            for (const auto& row : {std::pair{State::Off, "Off"}, {State::ProfileEmpty, "Profile"}, {State::ManualIdle, "Manual"}, {State::ManualHolding, "Manual"}})
            {
                CAPTURE(row.second);
                Board board;
                board.Show(row.first, IDLE);
                board.Do(KNOB);
                board.Choose("Mode");
                CHECK(board.GetSelected() == row.second);
            }
        }

        TEST_CASE("Choosing Profile with nothing loaded opens the list")
        {
            Board board;
            board.AddProfiles({"Anneal"});
            board.Publish();
            board.Do(KNOB);
            board.Choose("Mode");
            board.Choose("Profile");
            CHECK(board.Take().id == CommandId::SelectProfile);
            CHECK(board.GetTitle() == "LOAD A PROFILE");
            CHECK(board.GetSelected() == "Anneal");
            board.Turn(1);
            CHECK(board.GetSelected() == "Back");
            board.Do(KNOB);
            CHECK(board.GetTitle() == "OFF");
            CHECK(board.Take().id == CommandId::None);
        }

        TEST_CASE("A menu item that's no longer offered isn't chosen")
        {
            Board board;
            board.Load();
            board.Show(State::ProfileReady, LOADED);
            board.Do(KNOB);
            board.Turn(2);
            REQUIRE(board.GetSelected() == "Clear profile");
            board.Show(State::Off, IDLE);
            CHECK(board.GetSelected() == "Load a profile");
            board.Turn(1);
            board.Publish();
            CHECK(board.GetSelected() == "Hold a temperature"); // Still offered, so it stays
        }

        TEST_CASE("A manual hold starts at 100 C or 200 F, or at the present target")
        {
            Board celsius;
            celsius.Publish();
            celsius.Do(KNOB);
            celsius.Choose("Hold a temperature");
            CHECK(celsius.See().find("\n100\n") != std::string::npos);
            celsius.Do(START);
            celsius.Do(START);
            CHECK(celsius.Take().id == CommandId::SelectManual);
            CHECK(celsius.Take().id == CommandId::None); // Not until that's accepted
            celsius.Answer(Result::Accepted);
            const Command first = celsius.Take();
            CHECK(first.id == CommandId::SetTemp);
            CHECK(first.targetTemp == doctest::Approx(100.0F));
            celsius.Answer(Result::Accepted);
            CHECK(celsius.Take().id == CommandId::None);

            Board fahrenheit("Panel_Unit = 1\n");
            fahrenheit.Publish();
            fahrenheit.Do(KNOB);
            fahrenheit.Choose("Hold a temperature");
            CHECK(fahrenheit.See().find("\n200\n") != std::string::npos);

            fahrenheit.Hold(100.0F, 20.0F);
            fahrenheit.Do(KNOB); // Back
            fahrenheit.Do(KNOB);
            fahrenheit.Choose("Change temperature");
            CHECK(fahrenheit.See().find("\n212\n") != std::string::npos);
            fahrenheit.Do(START);
            CHECK(fahrenheit.See().find("Now 68") != std::string::npos);
            CHECK(fahrenheit.See().find("Heats to 212") != std::string::npos);
            fahrenheit.Do(START);
            const Command change = fahrenheit.Take();
            CHECK(change.id == CommandId::SetTemp);
            CHECK(change.targetTemp == doctest::Approx(100.0F));
            fahrenheit.Answer(Result::Accepted);
            CHECK(fahrenheit.Take().id == CommandId::None);
        }

        TEST_CASE("A profile's target isn't where a manual hold starts")
        {
            Board board;
            board.Load();
            board.Run(45min, 1U, 335.0F, 330.0F);
            board.Do(KNOB);
            board.Choose("Mode");
            board.Choose("Manual");
            CHECK(board.See().find("\n100\n") != std::string::npos);
        }

        TEST_CASE("Steps along a profile suit its length")
        {
            struct Row
            {
                std::uint32_t length;
                const char* first;
                Millis step;
            };
            for (const Row& row : {Row{599U, "Start at 0m 05s", 5s}, Row{600U, "Start at 1m 00s", 1min}, Row{7199U, "Start at 1m", 1min}, Row{7200U, "Start at 5m", 5min}})
            {
                CAPTURE(row.length);
                Board board;
                board.Load({{100.0F, static_cast<int>(row.length), 0}});
                board.Show(State::ProfileReady, LOADED);
                board.Do(KNOB);
                board.Do(KNOB);
                board.Turn(1);
                CHECK(board.GetTitle() == row.first);
                board.Do(KNOB);
                const Command jump = board.Take();
                CHECK(jump.id == CommandId::Jump);
                CHECK(std::chrono::seconds(jump.seconds) == row.step);
            }
        }

        TEST_CASE("Leaving the graph without moving sends nothing, and moving is forgotten")
        {
            Board board;
            board.Load();
            board.snapshot.profileElapsed = 100min;
            board.Show(State::ProfileReady, LOADED);
            board.Do(KNOB);
            board.Do(KNOB);
            CHECK(board.GetTitle() == "Start at 1h 40m");
            board.Do(KNOB);
            CHECK(board.Take().id == CommandId::None);

            board.Do(KNOB);
            board.Do(KNOB);
            board.Turn(1);
            board.now += 31s; // It goes back by itself
            board.Publish();
            board.Do(START);
            CHECK(board.GetTitle() == "START FROM 1h 40m?");
            board.Do(START);
            CHECK(board.Take().id == CommandId::Start);
            board.Answer(Result::Accepted);
            CHECK(board.Take().id == CommandId::None);
        }

        TEST_CASE("Starting part way jumps first, and starts only once that's accepted")
        {
            Board board;
            board.Load();
            board.Show(State::ProfileReady, LOADED);
            board.Do(KNOB);
            board.Do(KNOB);
            board.Turn(1);
            board.Do(START);
            board.Do(START);
            CHECK(board.Take().id == CommandId::Jump);
            board.Answer(Result::Accepted, 5U); // Someone else's
            CHECK(board.Take().id == CommandId::None);
            SUBCASE("Accepted")
            {
                board.Answer(Result::Accepted);
                CHECK(board.Take().id == CommandId::Start);
            }
            SUBCASE("Refused")
            {
                board.Answer(Result::InvalidPosition);
                CHECK(board.GetTitle() == "NOT STARTED");
                CHECK(board.Take().id == CommandId::None);
            }
            SUBCASE("Something else was chosen meanwhile")
            {
                board.Do(STOP);
                CHECK(board.Take().id == CommandId::Stop);
                board.Answer(Result::Accepted);
                board.Answer(Result::Accepted);
                CHECK(board.Take().id == CommandId::None);
            }
        }

        TEST_CASE("Loading replaces a start that's still waiting")
        {
            Board board;
            board.AddProfiles({"Bisque"});
            board.Load();
            board.Show(State::ProfileReady, LOADED);
            board.Do(KNOB);
            board.Do(KNOB);
            board.Turn(1);
            board.Do(START);
            board.Do(START);
            board.Do(KNOB);
            board.Choose("Load a profile");
            board.Do(KNOB);
            CHECK(board.Take().id == CommandId::Jump);
            CHECK(board.Take().id == CommandId::Load);
            board.Answer(Result::Accepted);
            board.Answer(Result::Accepted);
            CHECK(board.Take().id == CommandId::None);
        }

        TEST_CASE("It says when too many commands are waiting")
        {
            Board board;
            board.AddProfiles({"Anneal"});
            board.Load();
            board.Show(State::ProfileReady, LOADED);
            board.FillMailbox();
            board.Do(KNOB);
            board.Choose("Load a profile");
            board.Do(KNOB);
            CHECK(board.See() == "NOT LOADED\nToo many commands are\nwaiting. Try again.\n");
            CHECK(board.log.Count("NOT LOADED: Too many commands are waiting. Try again.") == 1);
            board.Do(START); // Only clears the message
            CHECK(board.GetTitle() == "READY");
            board.Do(KNOB);
            board.Choose("Clear profile");
            CHECK(board.See() == "NOT DONE\nToo many commands are\nwaiting. Try again.\n");
        }

        TEST_CASE("A profile outside the limits isn't loaded")
        {
            Board board("MAX_Temperature = 600\n");
            board.AddProfiles({"Anneal"});
            board.Publish();
            board.Do(KNOB);
            board.Choose("Load a profile");
            board.Do(KNOB);
            CHECK(board.GetTitle() == "NOT LOADED");
            CHECK(board.See().find("650") != std::string::npos);
            CHECK(board.Take().id == CommandId::None);
        }

        TEST_CASE("Refusals say what to do")
        {
            struct Row
            {
                Result result;
                const char* text;
            };
            for (const Row& row : {Row{Result::FaultActive, "NOT DONE\nFix the fault, then\n"}, Row{Result::FaultCausePresent, "NOT DONE\nError 103 is still\n"}})
            {
                Board board;
                board.Load();
                board.Show(State::ProfileReady, LOADED);
                board.Do(KNOB);
                board.Choose("Clear profile");
                (void)board.Take();
                board.Answer(row.result, FrontPanel::TICKET, FaultCode::CaseTooHot);
                CHECK_MESSAGE(board.See().find(row.text) == 0U, board.See());
            }
        }

        TEST_CASE("A menu item that has gone can't be chosen by mistake")
        {
            Board board;
            board.Load();
            board.Show(State::ProfileReady, LOADED);
            board.Do(KNOB);
            board.Turn(2);
            REQUIRE(board.GetSelected() == "Clear profile");
            board.snapshot.state = State::Off;
            board.snapshot.allowed = IDLE;
            board.mailbox.Publish(board.snapshot); // Just before the press
            board.Do(KNOB);
            CHECK(board.Take().id == CommandId::None);
            CHECK(board.GetTitle() == "LOAD A PROFILE");
        }

        TEST_CASE("A message goes away by itself, and what was behind it is the main screen")
        {
            for (const bool isLidOpen : {true, false})
            {
                Board board;
                board.Load();
                board.Show(State::ProfileReady, LOADED);
                board.Do(KNOB);
                board.snapshot.isLidClosed = !isLidOpen;
                board.snapshot.readings.isK2Closed = isLidOpen;
                board.Do(START);
                board.Publish();
                board.Do(START);
                CHECK(board.GetTitle() == "NOT STARTED");
                CHECK(board.Take().id == CommandId::None);
                SUBCASE("By itself")
                {
                    board.now += 31s;
                    board.Publish();
                }
                SUBCASE("With the knob")
                {
                    board.Do(KNOB);
                }
                CHECK(board.GetTitle() == (isLidOpen ? "LID IS OPEN" : "MAIN POWER IS OFF"));
            }
        }

        TEST_CASE("START during a run only goes back to the main screen, and STOP does from anywhere")
        {
            Board board;
            board.Load();
            board.Run(45min, 1U, 335.0F, 330.0F);
            board.Do(KNOB);
            board.Do(START);
            CHECK(board.GetTitle() == "HEATING");
            CHECK(board.Take().id == CommandId::None);
            board.Do(KNOB);
            board.Choose("Name and address");
            board.Do(STOP);
            CHECK(board.GetTitle() == "HEATING");
            const Command stop = board.Take();
            CHECK(stop.id == CommandId::Stop);
            CHECK(stop.ticket == FrontPanel::TICKET);

            board.Answer(Result::NotAllowedNow);
            CHECK(board.GetTitle() == "NOT DONE");
            board.Do(STOP);
            CHECK(board.GetTitle() == "HEATING"); // The message is gone too
            CHECK(board.Take().id == CommandId::Stop);
        }

        TEST_CASE("Confirming takes at least half a second, and with nothing to change sends nothing")
        {
            Board board;
            board.Load();
            board.snapshot.profileElapsed = board.snapshot.profileLength;
            board.Show(State::ProfileCompleted, LOADED);
            board.Do(START);
            CHECK(board.GetTitle() == "START PROFILE?"); // From the beginning again
            const Millis shown = board.now;
            board.panel.Handle(START, shown + 499ms);
            CHECK(board.Take().id == CommandId::None);
            board.panel.Handle(START, shown + 500ms);
            CHECK(board.Take().id == CommandId::Start);
            CHECK(board.GetTitle() == "FINISHED");

            Board running;
            running.Load();
            running.Run(45min, 1U, 335.0F, 330.0F);
            running.Do(KNOB);
            running.Choose("Jump to a point");
            running.Do(START);
            CHECK(running.GetTitle() == "JUMP TO HERE?");
            running.Do(START);
            CHECK(running.Take().id == CommandId::None); // It's already there
            CHECK(running.GetTitle() == "HEATING");
        }

        TEST_CASE("A profile that the control loop refuses is told, and a refusal ends what was to follow")
        {
            Board board;
            board.AddProfiles({"Bisque"});
            board.Load();
            board.Show(State::ProfileReady, LOADED);
            board.Do(KNOB);
            board.Choose("Load a profile");
            board.Do(KNOB);
            CHECK(board.Take().id == CommandId::Load);
            board.Answer(Result::NotAllowedNow);
            CHECK(board.GetTitle() == "NOT DONE");
            board.Do(KNOB);

            board.Do(KNOB);
            board.Do(KNOB);
            board.Turn(1);
            board.Do(START);
            board.Do(START);
            CHECK(board.Take().id == CommandId::Jump);
            board.Answer(Result::InvalidPosition);
            board.Do(KNOB);
            board.Do(KNOB);
            board.Choose("Clear profile");
            CHECK(board.Take().id == CommandId::Clear);
            board.Answer(Result::Accepted);
            CHECK(board.Take().id == CommandId::None);
        }

        TEST_CASE("Only a fault in a sensor says what's wrong with it")
        {
            Board board;
            board.snapshot.faultRecord.readings.caseError = SensorError::ShortToSupply;
            board.snapshot.faultRecord.readings.kilnError = SensorError::ShortToGround;
            const auto see = [&board](FaultCode aFault)
            {
                board.snapshot.fault = aFault;
                board.Show(State::Fault, ToBit(CommandId::ClearFault));
                return board.See();
            };
            CHECK(see(FaultCode::CaseTooHot).find("shorted") == std::string::npos);
            CHECK(see(FaultCode::CaseThermocouple).find("supply") != std::string::npos);
            CHECK(see(FaultCode::KilnThermocouple).find("ground") != std::string::npos);
        }

        TEST_CASE("Answers it didn't ask for change nothing")
        {
            Board board;
            board.Publish();
            const std::string before = board.See();
            board.Answer(Result::FaultActive);
            CHECK(board.See() == before);
        }

        TEST_CASE("It goes back, and dims, at exactly the right time")
        {
            Board board("Panel_Timeout = 20\n");
            board.Publish();
            board.Do(KNOB);
            const Millis start = board.now;
            board.now = start + 19999ms;
            board.Publish();
            CHECK(board.GetTitle() == "MENU");
            board.now = start + 20s;
            board.Publish();
            CHECK(board.GetTitle() == "OFF");
            board.now = start + 10min - 1ms;
            board.Publish();
            CHECK_FALSE(board.panel.IsDimmed());
            board.now = start + 10min;
            board.Publish();
            CHECK(board.panel.IsDimmed());
        }

        TEST_CASE("A fault brightens the screen and replaces what was there")
        {
            Board board;
            board.Publish();
            board.Do(START); // A message
            REQUIRE(board.GetTitle() == "NOT STARTED");
            board.now += 11min;
            board.snapshot.fault = FaultCode::CaseTooHot;
            board.Show(State::Fault, ToBit(CommandId::ClearFault));
            CHECK_FALSE(board.panel.IsDimmed());
            CHECK(board.GetTitle() == "FAULT 103");
            board.Do(KNOB);
            CHECK(board.GetTitle() == "MENU");
            board.snapshot.fault = FaultCode::None; // Cleared at the web page
            board.Show(State::Off, IDLE);
            CHECK(board.GetTitle() == "MENU"); // Good news doesn't interrupt
        }

        TEST_CASE("Turning fast is judged by the time since the last turn")
        {
            Board board;
            board.Load();
            board.Show(State::ProfileReady, LOADED);
            board.Do(KNOB);
            board.Do(KNOB);
            board.Turn(1);
            board.panel.Handle(PanelEvents{1U, 0U, false, false, false}, board.now + 60ms);
            CHECK(board.GetTitle() == "Start at 10m");
            board.panel.Handle(PanelEvents{1U, 0U, false, false, false}, board.now + 119ms);
            CHECK(board.GetTitle() == "Start at 35m");
            board.panel.Handle(PanelEvents{2U, 2U, false, false, false}, board.now + 3s); // Cancels out
            CHECK(board.GetTitle() == "Start at 35m");
            board.panel.Handle(PanelEvents{1U, 3U, false, false, false}, board.now + 4s);
            CHECK(board.GetTitle() == "Start at 25m");
        }
    }
}
