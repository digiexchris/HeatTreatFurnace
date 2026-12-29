#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>

#include "../Communication/TestClientEncoder.hpp"
#include "../Communication/mocks/MockTransport.hpp"
#include "../Control/FakeFurnace.hpp"
#include "../Storage/MemoryFileStore.hpp"
#include "App/FurnaceApp.hpp"
#include "Text/Fields.hpp"
#include "mocks/LogBackend.hpp"

#include <cmath>
#include <memory>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using namespace Communication;
    using trompeloeil::_;

    namespace
    {
        struct FakeSystemInfo : ISystemInfo
        {
            void WriteJson(etl::istring& aJson) override { aJson = R"({"VERSION":"test"})"; }
            [[nodiscard]] const char* GetVersion() const override { return "1.2.3-test"; }
        };

        /// One power-up of the whole furnace, using files and a kiln that outlive it
        struct Boot
        {
            static constexpr Millis CYCLE{100};
            using Message = etl::vector<uint8_t, MAX_MESSAGE_SIZE>;

            MockLogBackend backend{Log::LogLevel::None};
            std::unique_ptr<trompeloeil::expectation> allowLog = NAMED_ALLOW_CALL(backend, WriteLog(_, _, _));
            Log::LogService logger{&backend};
            MemoryFileStore& files;
            FakeFurnace& furnace;
            std::int64_t& timeMs; ///< The real time, which the furnace only knows if something tells it
            Millis uptime{0};
            MockTransport transport;
            FakeSystemInfo systemInfo;
            etl::circular_buffer<Storage::HistoryPoint, 100> history;
            App::FurnaceApp app;
            std::unique_ptr<ControlLoop> loop;

            Boot(MemoryFileStore& aStore, FakeFurnace& aFurnace, std::int64_t& aTimeMs)
                : files(aStore), furnace(aFurnace), timeMs(aTimeMs), app({aStore, history, 10s, transport, systemInfo, logger, nullptr})
            {
                furnace.SetSsr(SsrCommand{});
                furnace.SetK1(false);
                furnace.SetK2Hold(false);
                furnace.Advance(1s);
                app.Load();
                const ControlSettings settings = app.GetControlSettings();
                loop = std::make_unique<ControlLoop>(furnace, app.GetMailbox(), settings.config, settings.pid);
                app.Restore(*loop);
                app.Update(uptime);
                Run(200ms);
                furnace.PressOn();
                Run(200ms);
            }

            void Run(Millis aTime)
            {
                for (Millis time{0}; time < aTime; time += CYCLE)
                {
                    loop->Cycle(CYCLE);
                    timeMs += CYCLE.count();
                    uptime += CYCLE;
                    app.Update(uptime);
                    furnace.Advance(CYCLE);
                }
            }

            [[nodiscard]] Snapshot Get() { return app.GetMailbox().GetSnapshot(); }

            bool RunUntil(State aState, Millis aLimit)
            {
                for (Millis time{0}; time < aLimit && Get().state != aState; time += CYCLE)
                {
                    Run(CYCLE);
                }
                return Get().state == aState;
            }

            const ::Furnace::ServerEnvelope* Ask(const Message& aMessage)
            {
                transport.ClearSentMessages();
                app.GetMessageHandler().HandleMessage(1, aMessage.data(), aMessage.size());
                Run(200ms);
                REQUIRE(transport.GetSentMessages().size() == 1);
                return ::Furnace::GetServerEnvelope(transport.GetSentMessages()[0].data.data());
            }

            /// Returns the error, or an empty string if it worked
            std::string Send(const Message& aMessage)
            {
                const auto* ack = Ask(aMessage)->message_as_Ack();
                REQUIRE(ack != nullptr);
                CHECK(ack->success() == (ack->error() == nullptr));
                return ack->error() == nullptr ? "" : ack->error()->str();
            }

            std::string Preferences(const char* aJson) { return Send(TestClientEncoder::EncodeSavePreferencesRequest(1, aJson)); }
        };

        struct World
        {
            MemoryFileStore files;
            FakeFurnace furnace;
            std::int64_t timeMs = 1798381800000; // 2026-12-27 14:30
            bool hasInternet;
            std::unique_ptr<Boot> boot;

            explicit World(bool aHasInternet = true)
                : hasInternet(aHasInternet)
            {
                files.files[{Folder::Profiles, "test.json"}] =
                    R"({"unit":"C","segments":[{"target":100,"ramp_time":{"minutes":10},"dwell_time":{"minutes":5}},{"target":150,"ramp_time":{"minutes":10},"dwell_time":{"minutes":5}}]})";
                Restart();
            }

            /// Without any warning, as in a power cut
            Boot& Restart()
            {
                boot.reset();
                boot = std::make_unique<Boot>(files, furnace, timeMs);
                if (hasInternet)
                {
                    boot->app.SetInternetTime(timeMs);
                }
                return *boot;
            }

            void StartRun()
            {
                CHECK(boot->Send(TestClientEncoder::EncodeLoadCommand(1, "test")) == "");
                CHECK(boot->Send(TestClientEncoder::EncodeStartCommand(2)) == "");
                REQUIRE(boot->RunUntil(State::ProfileRunning, 10s));
            }

            void Resume()
            {
                CHECK(boot->Send(TestClientEncoder::EncodeSetModeCommand(3, ::Furnace::FurnaceMode::Profile)) == "");
                CHECK(boot->Get().state == State::ProfileStopped);
                CHECK(boot->Send(TestClientEncoder::EncodeStartCommand(4)) == "");
                REQUIRE(boot->RunUntil(State::ProfileRunning, 10s));
            }

            std::vector<std::string> GetLogNames() const
            {
                std::vector<std::string> names;
                for (const auto& [key, text] : files.files)
                {
                    if (key.first == Folder::Logs)
                    {
                        names.push_back(key.second);
                    }
                }
                return names;
            }
        };

        int Count(const std::string& aText, const std::string& aPart)
        {
            int count = 0;
            for (std::size_t at = aText.find(aPart); at != std::string::npos; at = aText.find(aPart, at + 1))
            {
                ++count;
            }
            return count;
        }
    }

    TEST_SUITE("Furnace app")
    {
        TEST_CASE("A power cut loses at most a minute, in a ramp or a dwell, and nothing heats until Start")
        {
            for (const Millis time : {Millis(5min), Millis(12min)})
            {
                CAPTURE(time.count());
                World world;
                world.StartRun();
                world.boot->Run(time);
                const RunPlace before = world.boot->Get().place;
                REQUIRE(before.isInProgress);

                Boot& boot = world.Restart();
                CHECK(boot.Get().state == State::Off);
                CHECK_FALSE(boot.Get().hasTarget);
                CHECK(boot.app.GetCurrentState().isRestored);
                CHECK(boot.app.GetCurrentState().restoredKilnTemp > 25.0F);
                const RunPlace after = boot.Get().place;
                CHECK(after.isInProgress);
                CHECK(after.segment == before.segment);
                CHECK(after.elapsed <= before.elapsed);
                CHECK(before.elapsed - after.elapsed <= 61s);
                CHECK(after.charge > 0.0);
                CHECK(after.charge <= before.charge + 0.01);

                boot.Run(5min);
                CHECK_FALSE(boot.furnace.k1);
                world.Resume();
                CHECK_FALSE(boot.app.GetCurrentState().isRestored);
                CHECK(boot.Get().runNumber == 1);
                REQUIRE(boot.RunUntil(State::ProfileCompleted, 2h));

                // The whole run is in one log
                REQUIRE(world.GetLogNames().size() == 1);
                CHECK(world.GetLogNames()[0] == "00001_test.csv");
                const std::string& log = world.files.At(Folder::Logs, world.GetLogNames()[0]);
                CHECK(Count(log, ",start,") == 1);
                CHECK(Count(log, ",resume,") == 1);
                CHECK(Count(log, ",completed,") == 1);
                CHECK(Count(log, "kwh") == 1);

                world.Restart();
                CHECK_FALSE(world.boot->Get().place.isInProgress);
                CHECK(world.boot->Get().profileName == "test.json");
            }
        }

        TEST_CASE("Stop saves the place exactly, and a manual hold doesn't lose it")
        {
            World world;
            world.StartRun();
            world.boot->Run(130s);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            const RunPlace before = world.boot->Get().place;
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetModeCommand(6, ::Furnace::FurnaceMode::Manual)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetTempCommand(7, 90.0F)) == "");
            REQUIRE(world.boot->RunUntil(State::ManualHolding, 10s));
            world.boot->Run(3min);
            // The hold's own energy, not the run's
            CHECK(world.boot->app.GetCurrentState().energy == 0.0F);
            CHECK(world.boot->Preferences(R"({"Supply_Voltage":240})") == "");
            CHECK(world.boot->app.GetCurrentState().energy == doctest::Approx(world.boot->Get().holdCharge * 240.0 / 3.6e6));

            world.Restart();
            CHECK(world.boot->Get().place.elapsed == before.elapsed);
            CHECK(world.boot->Get().place.charge == doctest::Approx(before.charge));
            world.Resume();
            CHECK(world.GetLogNames().size() == 1); // The hold hadn't been written before the power cut
        }

        TEST_CASE("A chosen start point survives a power cut, before a run and after a stop")
        {
            World world;
            CHECK(world.boot->Send(TestClientEncoder::EncodeLoadCommand(1, "test")) == "");
            world.boot->Run(1s);
            CHECK(world.boot->Send(TestClientEncoder::EncodeJumpCommand(2, 1000)) == "");
            world.boot->Run(1s);
            world.Restart();
            CHECK(world.boot->Get().profileElapsed == 1000s);
            CHECK_FALSE(world.boot->Get().place.isInProgress);
            CHECK_FALSE(world.boot->app.GetCurrentState().isRestored);
            CHECK(world.boot->app.GetCurrentState().placeSeconds == 1000);
            CHECK(world.boot->app.GetCurrentState().placeSegment == 2);

            world.StartRun();
            world.boot->Run(90s);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeJumpCommand(6, 600)) == "");
            world.boot->Run(1s);
            world.Restart();
            CHECK(world.boot->Get().profileElapsed == 600s);
            CHECK(world.boot->Get().place.isMoved);
            world.Resume();
            CHECK(world.boot->Get().runNumber == 1); // Still the same run
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(7)) == "");
            CHECK(world.GetLogNames().size() == 1);
        }

        TEST_CASE("Jumps and an open lid are in the run's log, which stays in one piece")
        {
            World world;
            world.StartRun();
            world.boot->Run(30s);
            CHECK(world.boot->Send(TestClientEncoder::EncodeJumpCommand(5, 700)) == "");
            world.boot->Run(30s);
            world.furnace.readings.isLidClosed = false;
            world.boot->Run(1min);
            CHECK(world.boot->app.GetCurrentState().isLidOpen);
            CHECK(world.boot->app.GetCurrentState().pauseLeftSeconds == doctest::Approx(840).epsilon(0.01));
            world.furnace.readings.isLidClosed = true;
            REQUIRE(world.boot->RunUntil(State::ProfileRunning, 10s));
            world.boot->Run(30s);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(6)) == "");
            REQUIRE(world.GetLogNames().size() == 1);
            const std::string& log = world.files.At(Folder::Logs, world.GetLogNames()[0]);
            CHECK(Count(log, ",0,1.2.3-test\n") + Count(log, ",1,1.2.3-test\n") == Count(log, ",start,") + Count(log, ",resume,"));
            for (const char* event : {",start,", ",jump,", ",lid open,", ",resume,", ",stop,"})
            {
                CAPTURE(event);
                CHECK(Count(log, event) == 1);
            }

            CHECK(world.boot->Send(TestClientEncoder::EncodeSetModeCommand(7, ::Furnace::FurnaceMode::Manual)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetTempCommand(8, 200.0F)) == "");
            REQUIRE(world.boot->RunUntil(State::ManualHolding, 10s));
            world.boot->Run(30s);
            world.furnace.readings.isLidClosed = false;
            world.boot->Run(10s);
            world.furnace.readings.isLidClosed = true;
            REQUIRE(world.boot->RunUntil(State::ManualHolding, 10s));
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(9)) == "");
            CHECK(world.GetLogNames().size() == 2);
        }

        TEST_CASE("Editing or deleting the file doesn't change an interrupted run")
        {
            World world;
            world.StartRun();
            world.boot->Run(3min);
            CHECK(world.boot->Send(TestClientEncoder::EncodeDeleteProfileRequest(1, "test")) == "");
            world.Restart();
            CHECK(world.boot->Get().place.isInProgress);
            world.Resume();
            CHECK(world.boot->Get().segmentCount == 2);
        }

        TEST_CASE("Loading or clearing a profile discards the saved place")
        {
            World world;
            world.StartRun();
            world.boot->Run(3min);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeLoadCommand(6, "test")) == "");
            world.Restart();
            CHECK_FALSE(world.boot->Get().place.isInProgress);
            CHECK(world.boot->Get().segmentCount == 2);

            CHECK(world.boot->Send(TestClientEncoder::EncodeSetModeCommand(7, ::Furnace::FurnaceMode::Profile)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeUnloadCommand(8)) == "");
            world.Restart();
            CHECK(world.boot->Get().segmentCount == 0);
        }

        TEST_CASE("Damaged saves are ignored")
        {
            World world;
            world.StartRun();
            world.boot->Run(3min);
            const auto files = world.files.files;

            world.files.At(Folder::State, "run-place").resize(60);
            world.Restart();
            CHECK_FALSE(world.boot->Get().place.isInProgress);
            CHECK(world.boot->Get().segmentCount == 2);

            // One digit changed, so it's still a possible place
            world.files.files = files;
            std::string& place = world.files.At(Folder::State, "run-place");
            char& digit = place[place.find("elapsed_ms = ") + 13];
            digit = digit == '9' ? '8' : '9';
            world.Restart();
            CHECK_FALSE(world.boot->Get().place.isInProgress);

            world.files.files = files;
            // Still valid JSON, but another temperature
            std::string& profile = world.files.At(Folder::State, "run-profile");
            profile[profile.find("100")] = '9';
            world.Restart();
            CHECK(world.boot->Get().segmentCount == 0);
            CHECK_FALSE(world.boot->Get().place.isInProgress);

            world.files.files = files;
            world.files.files[{Folder::State, "safety"}] = "fault = 0\n";
            world.Restart();
            CHECK(world.boot->Get().fault == FaultCode::SavedDataDamaged);
            CHECK(world.boot->Get().place.isInProgress);
        }

        TEST_CASE("A fault keeps the place, and is in the log")
        {
            World world;
            world.StartRun();
            world.boot->Run(90s);
            world.furnace.readings.caseTemp = 90.0F;
            world.boot->Run(1s);
            CHECK(world.files.At(Folder::Logs, world.GetLogNames().at(0)).find(",fault 103,") != std::string::npos);
            world.furnace.readings.caseTemp = 30.0F;
            world.Restart();
            CHECK(world.boot->Get().fault == FaultCode::CaseTooHot);
            CHECK(world.boot->Get().place.isInProgress);
            CHECK(world.boot->Get().place.elapsed.count() > 0);
        }

        TEST_CASE("The place is saved once a minute while running, and never while idle")
        {
            World world;
            world.StartRun();
            world.boot->Run(10min);
            const int writes = world.files.writes["run-place"];
            CHECK(writes >= 10);
            CHECK(writes <= 12);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            const int stopped = world.files.writes["run-place"];
            world.boot->Run(59min);
            CHECK(world.files.writes["run-place"] == stopped);
            world.boot->Run(1h);
            CHECK(world.files.writes["run-place"] == stopped + 1); // The run is over
            CHECK(world.files.writes["run-profile"] == 1);
        }

        TEST_CASE("Energy in the log and state match the current")
        {
            World world;
            CHECK(world.boot->Preferences(R"({"Supply_Voltage":240})") == "");
            world.StartRun();
            world.boot->Run(4min);
            CHECK(world.boot->Send(TestClientEncoder::EncodeCalibrateCurrentCommand(9, 20.0F)) == "");
            REQUIRE(world.boot->RunUntil(State::ProfileCompleted, 2h));
            const float energy = world.boot->app.GetCurrentState().energy;
            CHECK(energy == doctest::Approx(world.boot->Get().totals.charge * 240.0 / 3.6e6).epsilon(0.01));
            CHECK(energy > 0.1F);
            const std::string& log = world.files.At(Folder::Logs, world.GetLogNames().at(0));
            std::string last = log.substr(log.rfind('\n', log.size() - 2) + 1);
            for (int i = 0; i < 9; ++i)
            {
                last.erase(0, last.find(',') + 1);
            }
            CHECK(std::stof(last) == doctest::Approx(energy).epsilon(0.01));
        }

        TEST_CASE("Drift is told once 5 runs agree, unless dismissed or turned off")
        {
            World world;
            Boot* boot = world.boot.get();
            CHECK(boot->Send(TestClientEncoder::EncodeLearnCurrentCommand(1)) == "Calibrate the current sensor first.");
            world.furnace.heatRate = 5.0F;
            const auto hold = [&world, &boot](Millis aTime)
            {
                world.furnace.readings.kilnTemp = 260.0F;
                CHECK(boot->Send(TestClientEncoder::EncodeSetModeCommand(1, ::Furnace::FurnaceMode::Manual)) == "");
                CHECK(boot->Send(TestClientEncoder::EncodeSetTempCommand(2, 900.0F)) == "");
                boot->Run(aTime);
            };
            hold(20s);
            CHECK(boot->Send(TestClientEncoder::EncodeCalibrateCurrentCommand(3, 20.0F)) == "");
            boot->Run(40s);
            CHECK(boot->Send(TestClientEncoder::EncodeStopCommand(4)) == "");

            world.furnace.elementCurrent = 17.0F;
            for (int run = 0; run < 5; ++run)
            {
                CHECK(boot->app.GetCurrentState().driftPercent == 0);
                if (run == 2)
                {
                    boot = &world.Restart();
                }
                hold(60s);
                CHECK(boot->Send(TestClientEncoder::EncodeStopCommand(4)) == "");
            }
            CHECK(boot->app.GetCurrentState().driftPercent == -10);
            CHECK(boot->app.GetCurrentState().ageingPercent < -5.0F);
            CHECK(boot->Preferences(R"({"Drift_Reminder":0})") == "");
            CHECK(boot->app.GetCurrentState().driftPercent == 0);
            CHECK(boot->Preferences(R"({"Drift_Reminder":1})") == "");
            CHECK(boot->app.GetCurrentState().driftPercent == -10);
            CHECK(boot->Send(TestClientEncoder::EncodeDismissDriftCommand(5)) == "");
            CHECK(boot->app.GetCurrentState().driftPercent == 0);

            CHECK(boot->Send(TestClientEncoder::EncodeLearnCurrentCommand(6)) == "");
            boot = &world.Restart();
            CHECK(boot->app.GetCurrentState().ageingPercent == 0.0F);
            CHECK(boot->Get().calibration.isCalibrated);
        }

        TEST_CASE("A backup restores everything on another controller, and a bad one changes nothing")
        {
            World old;
            CHECK(old.boot->Preferences(R"({"Supply_Voltage":240,"PID_Kp":33,"MAX_Temperature":1100})") == "");
            old.StartRun();
            old.boot->Run(4min);
            CHECK(old.boot->Send(TestClientEncoder::EncodeCalibrateCurrentCommand(1, 17.5F)) == "");
            REQUIRE(old.boot->RunUntil(State::ProfileCompleted, 2h));
            CHECK(old.boot->Send(TestClientEncoder::EncodeStopCommand(2)) == "");
            old.boot->Run(1s);

            Backup backup;
            backup.preferences = old.boot->Ask(TestClientEncoder::EncodeGetPreferencesRequest(3))->message_as_PreferencesResponse()->json()->str();
            const auto* const response = old.boot->Ask(TestClientEncoder::EncodeGetBackupRequest(4))->message_as_BackupResponse();
            REQUIRE(response != nullptr);
            backup.calibration = response->calibration()->str();
            backup.elements = response->elements()->str();
            backup.last_runs = response->last_runs()->str();
            const Snapshot before = old.boot->Get();
            const auto lastRun = old.boot->app.GetCurrentState().lastRun;
            REQUIRE(lastRun.has_value());

            World other;
            other.timeMs += 1000LL * 86400LL * 30LL;
            other.boot->Run(1h);
            const auto files = other.files.files;
            const auto restore = [&other](const Backup& aBackup) { return other.boot->Send(TestClientEncoder::EncodeRestoreBackupRequest(5, aBackup)); };

            // Checking alone changes nothing, and neither does a backup that's wrong in one place
            backup.check_only = true;
            CHECK(restore(backup) == "");
            backup.check_only = false;
            for (std::string Backup::* part : {&Backup::calibration, &Backup::elements,
                                                                       &Backup::last_runs})
            {
                Backup damaged = backup;
                std::string& text = damaged.*part;
                text.at(text.find('.') - 1) = (text.at(text.find('.') - 1) == '9') ? '8' : '9';
                CHECK(restore(damaged) == "The measurements in the backup are damaged");
                (damaged.*part).clear();
                CHECK(restore(damaged) == "The measurements in the backup are damaged");
            }
            Backup wrong = backup;
            wrong.preferences = R"({"PID_Kp":44,"MAX_Temperature":5000})";
            CHECK(restore(wrong).find("MAX_Temperature") != std::string::npos);
            CHECK_FALSE(other.boot->Get().calibration.isCalibrated);
            CHECK(other.files.files.at({Folder::Profiles, "test.json"}) == files.at({Folder::Profiles, "test.json"}));
            CHECK_FALSE(other.boot->app.GetCurrentState().isVoltageKnown);

            CHECK(restore(backup) == "");
            other.boot->Run(1s);
            for (int start = 0; start < 2; ++start)
            {
                CHECK(other.boot->app.GetControlSettings().pid.kp == doctest::Approx(33.0));
                CHECK(other.boot->app.GetCurrentState().isVoltageKnown);
                const Snapshot after = other.boot->Get();
                CHECK(after.calibration.isCalibrated);
                CHECK(after.calibration.factor == doctest::Approx(before.calibration.factor));
                CHECK(after.calibration.normalCurrent == doctest::Approx(17.5F));
                int learned = 0;
                for (std::size_t band = 0; band < after.elements.bands.size(); ++band)
                {
                    CHECK(after.elements.bands.at(band).current == doctest::Approx(before.elements.bands.at(band).current));
                    CHECK(after.elements.bands.at(band).reference == doctest::Approx(before.elements.bands.at(band).reference));
                    learned += after.elements.bands.at(band).current > 0.0F ? 1 : 0;
                }
                CHECK(learned > 0);
                CHECK(other.boot->Send(TestClientEncoder::EncodeLoadCommand(6, "test.json")) == "");
                other.boot->Run(1s);
                const auto restored = other.boot->app.GetCurrentState().lastRun;
                REQUIRE(restored.has_value());
                CHECK(restored->energy == doctest::Approx(lastRun->energy).epsilon(0.001));
                CHECK(restored->endTimeMs == lastRun->endTimeMs);
                other.Restart();
            }
        }

        TEST_CASE("A backup isn't restored while heating, and one without a calibration keeps the furnace's own")
        {
            World world;
            Backup backup;
            backup.preferences = "{}";
            const auto* const response = world.boot->Ask(TestClientEncoder::EncodeGetBackupRequest(1))->message_as_BackupResponse();
            backup.calibration = response->calibration()->str();
            backup.elements = response->elements()->str();
            backup.last_runs = response->last_runs()->str();

            world.StartRun();
            world.boot->Run(4min);
            CHECK(world.boot->Send(TestClientEncoder::EncodeCalibrateCurrentCommand(2, 17.5F)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeRestoreBackupRequest(3, backup)).find("Press Stop first") != std::string::npos);
            CHECK(world.boot->Get().state == State::ProfileRunning);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(4)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeRestoreBackupRequest(5, backup)) == "");
            CHECK(world.boot->Get().calibration.normalCurrent == doctest::Approx(17.5F));
        }

        TEST_CASE("The last run is saved once a run is over, however it ends")
        {
            enum class End { Completed, Cleared, Loaded, Restarted, LeftForAnHour };
            for (const End end : {End::Completed, End::Cleared, End::Loaded, End::Restarted, End::LeftForAnHour})
            {
                CAPTURE(static_cast<int>(end));
                World world;
                CHECK(world.boot->Preferences(R"({"Supply_Voltage":240})") == "");
                world.StartRun();
                CHECK_FALSE(world.boot->app.GetCurrentState().lastRun.has_value());
                world.boot->Run(4min);
                CHECK(world.boot->Send(TestClientEncoder::EncodeCalibrateCurrentCommand(9, 28.0F)) == "");
                world.boot->Run(1min);
                if (end == End::Completed)
                {
                    REQUIRE(world.boot->RunUntil(State::ProfileCompleted, 2h));
                }
                else
                {
                    CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
                }
                const FurnaceStateData run = world.boot->app.GetCurrentState();
                CHECK(run.energy > 0.0F);
                CHECK(run.runSeconds >= 300);
                const std::int64_t stopTime = world.timeMs;
                if (end != End::Completed)
                {
                    world.boot->Run(10s);
                    CHECK_FALSE(world.boot->app.GetCurrentState().lastRun.has_value()); // It could still carry on
                }
                switch (end)
                {
                case End::Cleared:
                    CHECK(world.boot->Send(TestClientEncoder::EncodeUnloadCommand(6)) == "");
                    CHECK(world.boot->Send(TestClientEncoder::EncodeLoadCommand(7, "test")) == "");
                    break;
                case End::Loaded:
                    CHECK(world.boot->Send(TestClientEncoder::EncodeLoadCommand(7, "test")) == "");
                    break;
                case End::Restarted:
                    CHECK(world.boot->Send(TestClientEncoder::EncodeJumpCommand(6, 0)) == "");
                    CHECK(world.boot->Send(TestClientEncoder::EncodeStartCommand(7)) == "");
                    REQUIRE(world.boot->RunUntil(State::ProfileRunning, 10s));
                    break;
                case End::LeftForAnHour:
                    world.boot->Run(1h);
                    CHECK(world.boot->app.GetCurrentState().isRunEnded);
                    break;
                case End::Completed:
                default:
                    break;
                }
                world.boot->Run(1s);

                world.Restart();
                const std::optional<LastRunData> last = world.boot->app.GetCurrentState().lastRun;
                REQUIRE(last.has_value());
                CHECK(last->timeSeconds == doctest::Approx(run.runSeconds).epsilon(0.01));
                CHECK(last->hasEnergy);
                CHECK(last->energy == doctest::Approx(run.energy).epsilon(0.01));
                CHECK(std::abs(last->endTimeMs - stopTime) <= 1500);
                CHECK_FALSE(last->isEdited);
            }
        }

        TEST_CASE("The last run is listed, marked when the profile is edited, and deleted with it")
        {
            World world;
            const auto list = [&world]()
            {
                const auto* profiles = world.boot->Ask(TestClientEncoder::EncodeListProfilesRequest(1))->message_as_ProfileListResponse()->profiles();
                REQUIRE(profiles->size() == 1);
                return profiles->Get(0)->last_run();
            };
            const std::string text = world.files.At(Folder::Profiles, "test.json");
            CHECK(list() == nullptr);
            world.StartRun();
            world.boot->Run(2min);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeUnloadCommand(6)) == "");
            REQUIRE(list() != nullptr);
            CHECK(list()->time_s() == doctest::Approx(120).epsilon(0.05));
            CHECK_FALSE(list()->has_energy()); // No line voltage or calibration
            CHECK_FALSE(list()->edited());

            CHECK(world.boot->Send(TestClientEncoder::EncodeSaveProfileRequest(7, "test", text.c_str())) == "");
            CHECK(list()->edited());
            world.Restart();
            CHECK(list()->edited());

            CHECK(world.boot->Send(TestClientEncoder::EncodeDeleteProfileRequest(8, "test")) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeSaveProfileRequest(9, "test", text.c_str())) == "");
            CHECK(list() == nullptr);

            // Deleted while it's loaded, so there's nothing to keep the figures for
            world.StartRun();
            CHECK(world.boot->Send(TestClientEncoder::EncodeDeleteProfileRequest(8, "test")) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeUnloadCommand(6)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeSaveProfileRequest(9, "test", text.c_str())) == "");
            CHECK(list() == nullptr);

            world.StartRun();
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeUnloadCommand(6)) == "");
            world.files.At(Folder::State, "last-runs").replace(12, 1, "x");
            world.Restart();
            CHECK(list() == nullptr);
        }

        TEST_CASE("A run's start time and totals survive a restart, and a hold has its own")
        {
            World world;
            world.StartRun();
            const std::int64_t start = world.boot->app.GetCurrentState().startTimeMs;
            CHECK(std::abs(start - world.timeMs) <= 1000);
            world.boot->Run(5min);
            world.Restart();
            CHECK(world.boot->app.GetCurrentState().runSeconds >= 240);
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetModeCommand(6, ::Furnace::FurnaceMode::Manual)) == "");
            CHECK(world.boot->app.GetCurrentState().startTimeMs == 0);
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetTempCommand(7, 90.0F)) == "");
            REQUIRE(world.boot->RunUntil(State::ManualHolding, 10s));
            world.boot->Run(1min);
            CHECK(std::abs(world.boot->app.GetCurrentState().startTimeMs - (world.timeMs - 60000)) <= 1000);
            CHECK(world.boot->app.GetCurrentState().holdSeconds == 60);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(8)) == "");
            world.Resume();
            CHECK(world.boot->app.GetCurrentState().startTimeMs == start);
        }

        TEST_CASE("Power in kW needs the line voltage and a calibration, and logs leave out energy without a voltage")
        {
            World world;
            world.StartRun();
            world.boot->Run(4min);
            CHECK(world.boot->app.GetCurrentState().heatPercent > 0);
            CHECK(world.boot->app.GetCurrentState().powerKw == 0.0F);
            CHECK_FALSE(world.boot->app.GetCurrentState().isVoltageKnown);
            CHECK(world.boot->Preferences(R"({"Supply_Voltage":"abc"})") != "");
            CHECK(world.boot->Preferences(R"({"Supply_Voltage":0})") != "");
            CHECK(world.boot->Preferences(R"({"Supply_Voltage":200})") == "");
            CHECK(world.boot->app.GetCurrentState().powerKw == 0.0F);
            CHECK(world.boot->Send(TestClientEncoder::EncodeCalibrateCurrentCommand(9, 25.0F)) == "");
            const float percent = world.boot->Get().power;
            CHECK(percent > 1.0F);
            CHECK(world.boot->app.GetCurrentState().powerKw == doctest::Approx(percent / 100.0F * 5.0F).epsilon(0.02));
            CHECK(world.boot->app.GetCurrentState().isVoltageKnown);
            CHECK(world.boot->Preferences(R"({"Supply_Voltage":""})") == "");
            CHECK(world.boot->app.GetCurrentState().energy == 0.0F);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            const std::string& log = world.files.At(Folder::Logs, world.GetLogNames().at(0));
            const std::string first = log.substr(log.find(",start,"), 80);
            CHECK(first.find(",,0,0,1.2.3-test\n") != std::string::npos);
        }

        TEST_CASE("Old logs are deleted to stay within the limits, but never the current ones")
        {
            World world;
            CHECK(world.boot->Preferences(R"({"LOG_Files_Limit":3})") == "");
            for (int i = 1; i <= 6; ++i)
            {
                world.files.files[{Folder::Logs, "0000" + std::to_string(i) + "_old.csv"}] = std::string(1000, 'x');
            }
            world.StartRun();
            world.boot->Run(6min);
            CHECK(world.GetLogNames().size() == 3);
            CHECK(world.GetLogNames()[0] == "00005_old.csv");

            world.files.capacity = 10; // Less than a quarter is free, whatever is deleted
            world.boot->Run(6min);
            REQUIRE(world.GetLogNames().size() == 1);
            CHECK(world.GetLogNames()[0].find("test") != std::string::npos);
            CHECK(world.files.At(Folder::Logs, world.GetLogNames()[0]).find(",start,") != std::string::npos);
        }

        TEST_CASE("A long log is read in parts")
        {
            World world;
            std::string text;
            while (text.size() < 25000)
            {
                text += std::to_string(text.size()) + ",";
            }
            world.files.files[{Folder::Logs, "long.csv"}] = text;
            std::string read;
            for (int i = 0; i < 3; ++i)
            {
                const auto* part = world.boot->Ask(TestClientEncoder::EncodeGetLogRequest(1, "long.csv", static_cast<uint32_t>(read.size())))->message_as_LogContentResponse();
                REQUIRE(part != nullptr);
                CHECK(part->size() == text.size());
                CHECK(part->offset() == read.size());
                read += part->content()->str();
            }
            CHECK(read == text);

            for (const char* name : {"../state/config.conf", "missing.csv", "config.conf", ""})
            {
                CHECK(world.boot->Ask(TestClientEncoder::EncodeGetLogRequest(1, name, 0))->message_type() == ::Furnace::ServerMessage::Error);
            }
            CHECK(world.boot->Ask(TestClientEncoder::EncodeGetLogRequest(1, "long.csv", 30000))->message_type() == ::Furnace::ServerMessage::Error);

            const auto* list = world.boot->Ask(TestClientEncoder::EncodeListLogsRequest(1))->message_as_LogListResponse();
            REQUIRE(list != nullptr);
            CHECK(list->logs()->size() == 1);
        }

        TEST_CASE("History is paged, and survives a restart")
        {
            World world;
            world.StartRun();
            world.boot->Run(30min);

            const auto read = [&world](int aLimit)
            {
                std::vector<std::uint32_t> times;
                bool hasMore = true;
                while (hasMore)
                {
                    const auto* page = world.boot->Ask(TestClientEncoder::EncodeHistoryRequest(1, times.empty() ? 0 : times.back(), aLimit))->message_as_HistoryResponse();
                    REQUIRE(page != nullptr);
                    REQUIRE(page->data()->size() <= 30);
                    for (const auto* point : *page->data())
                    {
                        times.push_back(point->clock_s());
                    }
                    hasMore = page->has_more();
                }
                return times;
            };

            const auto times = read(30);
            REQUIRE(times.size() == 100); // The buffer is full
            for (std::size_t i = 1; i < times.size(); ++i)
            {
                CHECK(times[i] - times[i - 1] == 10);
            }
            const auto* page = world.boot->Ask(TestClientEncoder::EncodeHistoryRequest(1, times[97], 1))->message_as_HistoryResponse();
            CHECK(page->interval_ms() == 10000);
            CHECK(page->max_age_ms() == 1000000);
            CHECK(page->data()->Get(0)->kiln_temp() == doctest::Approx(world.boot->Get().readings.kilnTemp).epsilon(0.05));
            CHECK(page->data()->Get(0)->case_temp() == doctest::Approx(20.0F));

            world.Restart();
            const auto restored = read(30);
            CHECK(restored.size() >= 70); // Up to 5 minutes are lost
            CHECK(times.back() - restored.back() <= 300);
            world.boot->Run(30min);
            CHECK(read(30).size() == 100);
        }

        TEST_CASE("History and the run log record the place in the profile, waiting, and the lid")
        {
            World world;
            const auto last = [&world] { return world.boot->history.back(); };
            CHECK(world.boot->Send(TestClientEncoder::EncodeLoadCommand(1, "test")) == "");
            world.boot->Run(20s);
            CHECK_FALSE(last().hasPlace);
            CHECK_FALSE(world.boot->app.GetCurrentState().hasStoppedPlace);

            world.StartRun();
            world.boot->Run(3min);
            CHECK(last().hasPlace);
            const auto place = static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(world.boot->Get().profileElapsed).count());
            CHECK(place > 60);
            CHECK(static_cast<int>(last().place) == doctest::Approx(place).epsilon(0.15));
            CHECK_FALSE(last().isWaiting);
            CHECK_FALSE(last().isLidOpen);

            // Far ahead, so it has to catch up
            CHECK(world.boot->Send(TestClientEncoder::EncodeJumpCommand(3, 1500)) == "");
            world.boot->Run(25s);
            CHECK(last().isWaiting);
            CHECK(last().place == 1500);
            CHECK(last().power > 0);

            const auto* page = world.boot->Ask(TestClientEncoder::EncodeHistoryRequest(4, 0, 0))->message_as_HistoryResponse();
            REQUIRE(page != nullptr);
            const auto* sent = page->data()->Get(page->data()->size() - 1);
            CHECK(sent->waiting());
            CHECK(sent->has_place());
            CHECK(sent->place_s() == 1500);
            CHECK(sent->set_temp() == doctest::Approx(150.0F));
            CHECK(sent->heat_percent() == doctest::Approx(50).epsilon(0.03));
            CHECK(sent->element_current() == doctest::Approx(10.0F).epsilon(0.03)); // The average, on for half the time
            CHECK_FALSE(sent->lid_open());

            // An open lid isn't catching up
            world.furnace.readings.isLidClosed = false;
            world.boot->Run(15s);
            CHECK(last().isLidOpen);
            CHECK_FALSE(last().isWaiting);
            CHECK(last().hasPlace);
            page = world.boot->Ask(TestClientEncoder::EncodeHistoryRequest(4, 0, 0))->message_as_HistoryResponse();
            REQUIRE(page != nullptr);
            CHECK(page->data()->Get(page->data()->size() - 1)->lid_open());
            world.furnace.readings.isLidClosed = true;

            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            world.boot->Run(6min);
            CHECK(last().hasPlace);
            CHECK(last().place == 1500);
            CHECK_FALSE(last().isWaiting);
            const std::string& log = world.files.At(Folder::Logs, world.GetLogNames()[0]);
            CHECK(Count(log, ",1500,1,\n") >= 1);

            // Where it stopped is still known once the start point is moved
            CHECK(world.boot->Send(TestClientEncoder::EncodeJumpCommand(5, 60)) == "");
            CHECK(world.boot->app.GetCurrentState().placeSeconds == 60);
            CHECK(world.boot->app.GetCurrentState().hasStoppedPlace);
            CHECK(world.boot->app.GetCurrentState().stoppedPlaceSeconds == 1500);
            CHECK(world.boot->Send(TestClientEncoder::EncodeJumpCommand(5, 1500)) == "");

            const auto saved = world.boot->history.back();
            world.Restart();
            REQUIRE(world.boot->history.size() > 10);
            const Storage::HistoryPoint* restored = nullptr;
            for (const Storage::HistoryPoint& point : world.boot->history)
            {
                restored = (point.isLidOpen && point.place == saved.place) ? &point : restored;
            }
            REQUIRE(restored != nullptr);
            CHECK(restored->hasPlace);

            CHECK(world.boot->Send(TestClientEncoder::EncodeSetModeCommand(6, ::Furnace::FurnaceMode::Manual)) == "");
            world.boot->Run(15s);
            CHECK_FALSE(last().hasPlace);
        }

        TEST_CASE("Damaged history rows are skipped, and the rest stay in order")
        {
            World world;
            const std::int64_t now = 100000;
            const auto row = [now](int anOffset) { return std::to_string(now + anOffset) + ",200,0,200,0,0,0,0,0,0\n"; };
            world.files.files[{Folder::State, "history-1"}] = row(-50) + row(-40) + row(-45) + "junk\n" + std::to_string(now - 35) + ",99999,0,0,0,0,0,0,0,0\n" + std::to_string(now - 34) + ",200,0,200,0,0,0,2,0,0\n" + std::to_string(now - 33) + ",200,0,200,0,0\n" + row(-30) + "17983";
            world.Restart();
            std::vector<std::int64_t> times;
            for (const Storage::HistoryPoint& point : world.boot->history)
            {
                times.push_back(static_cast<std::int64_t>(point.time) - now);
            }
            REQUIRE(times.size() >= 3);
            CHECK(times[0] == -50);
            CHECK(times[1] == -40);
            CHECK(times[2] == -30);
        }

        TEST_CASE("A full page of history and a full list of logs fit in a message")
        {
            World world;
            Storage::HistoryPage page;
            while (!page.full())
            {
                page.push_back({4000000000U, 12000, 12000, 700, 600, 4000000000U, 100U, true, true, true});
            }
            etl::circular_buffer<Storage::HistoryPoint, 4> buffer;
            const Storage::HistoryStore store(world.files, buffer, 10s, world.boot->logger);
            Storage::FurnaceClock clock(world.files, world.boot->logger);
            for (int i = 0; i < 40; ++i)
            {
                clock.Load(0U);
                clock.SetTime(1800000000000, Storage::TimeSource::Internet);
            }
            CHECK(clock.GetStartups().size() == Storage::FurnaceClock::MAX_STARTUPS);
            auto message = std::make_unique<Boot::Message>();
            CHECK(MessageCodec::EncodeHistoryResponse(1, store, clock.GetStartups(), page, true, *message) > 0);

            for (std::size_t i = 0; i < Storage::MAX_FILES; ++i)
            {
                std::string name(Storage::MAX_FILE_NAME, 'n');
                name.replace(0, 3, std::to_string(100 + i));
                world.files.files[{Folder::Logs, name}] = "time,clock_s\n2026-12-27T14:30:05Z,5,\n";
            }
            Storage::LogStore logs(world.files, world.boot->logger);
            logs.UpdateList();
            REQUIRE(logs.GetList().full());
            CHECK(MessageCodec::EncodeLogListResponse(1, logs, clock, *message) > 0);
        }

        TEST_CASE("Without the time, everything is recorded in order, and dated once something tells it")
        {
            World world(false);
            world.StartRun();
            world.boot->Run(7min);
            const auto firstPoints = world.boot->history.size();
            CHECK(firstPoints > 30);
            CHECK(world.boot->app.GetCurrentState().currTimeMs == 0);
            CHECK(world.boot->app.GetCurrentState().startTimeMs == 0);
            CHECK(world.boot->app.GetCurrentState().timeSource == ::Furnace::TimeSource::None);
            const auto start = [&world](unsigned anIndex)
            {
                const auto* list = world.boot->Ask(TestClientEncoder::EncodeListLogsRequest(1))->message_as_LogListResponse();
                return list->logs()->Get(anIndex)->start()->str();
            };
            CHECK(start(0) == "");
            const std::string& log = world.files.At(Folder::Logs, "00001_test.csv");
            CHECK(Count(log, "\n,60") >= 1);

            // Restarted in the middle of the run, twice, still without the time
            const std::uint32_t before = world.boot->history.back().time;
            world.Restart();
            CHECK(world.boot->Get().place.isInProgress);
            world.Resume();
            world.boot->Run(6min);
            CHECK(world.boot->history.back().time > before + 360U);
            for (std::size_t i = 1; i < world.boot->history.size(); ++i)
            {
                REQUIRE(world.boot->history[i].time > world.boot->history[i - 1].time);
            }
            CHECK(world.GetLogNames().size() == 1);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeUnloadCommand(6)) == "");
            CHECK(world.boot->app.GetCurrentState().timeSource == ::Furnace::TimeSource::None);
            CHECK(world.boot->Send(TestClientEncoder::EncodeLoadCommand(7, "test")) == "");
            REQUIRE(world.boot->app.GetCurrentState().lastRun.has_value());
            CHECK(world.boot->app.GetCurrentState().lastRun->endTimeMs == 0);
            const std::int64_t end = world.timeMs;

            // A browser connects hours later, and dates what it can: everything since the restart
            world.StartRun();
            const std::int64_t second = world.timeMs;
            world.boot->Run(2h);
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetClockCommand(9, world.timeMs)) == "");
            CHECK(std::abs(world.boot->app.GetCurrentState().currTimeMs - world.timeMs) <= 300);
            CHECK(world.boot->app.GetCurrentState().timeSource == ::Furnace::TimeSource::Browser);
            CHECK(std::abs(world.boot->app.GetCurrentState().lastRun->endTimeMs - end) <= 2000);
            CHECK(start(1) == ""); // The newest is first
            etl::string<24> expected;
            HeatTreatFurnace::Text::AppendTime(expected, second);
            CHECK(start(0).substr(0, 16) == std::string(expected.c_str()).substr(0, 16));

            // Those dates are kept
            world.Restart();
            CHECK(world.boot->app.GetCurrentState().currTimeMs == 0);
            CHECK(start(0).substr(0, 16) == std::string(expected.c_str()).substr(0, 16));
        }

        TEST_CASE("Internet time replaces a browser's, and a browser never replaces either")
        {
            World world(false);
            const std::int64_t wrong = world.timeMs - 86400000;
            const auto now = [&world] { return world.boot->app.GetCurrentState().currTimeMs; };
            world.StartRun();
            world.boot->Run(1min);

            CHECK(world.boot->Send(TestClientEncoder::EncodeSetClockCommand(1, 5000)) == ""); // A clock that isn't set
            CHECK(now() == 0);
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetClockCommand(1, INT64_MAX)) == "");
            CHECK(now() == 0);
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetClockCommand(1, wrong)) == "");
            const std::int64_t first = now();
            CHECK(first != 0);
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetClockCommand(1, world.timeMs)) == "");
            CHECK(now() - first < 1000);

            world.boot->app.SetInternetTime(world.timeMs);
            CHECK(std::abs(now() - world.timeMs) <= 300);
            CHECK(world.boot->app.GetCurrentState().timeSource == ::Furnace::TimeSource::Internet);
            CHECK(std::abs(world.boot->app.GetCurrentState().startTimeMs - (world.timeMs - 60000)) <= 2000);
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetClockCommand(1, wrong)) == "");
            CHECK(std::abs(now() - world.timeMs) <= 300);

            // It comes again and again. Tiny corrections aren't worth writing to flash
            const int writes = world.files.writes["clock"];
            world.boot->app.SetInternetTime(world.timeMs + 200);
            CHECK(world.files.writes["clock"] == writes);
            world.boot->app.SetInternetTime(world.timeMs + 5000);
            CHECK(std::abs(now() - (world.timeMs + 5000)) <= 300);
        }

        TEST_CASE("The clock carries on after what was recorded, even if its file is lost")
        {
            World world(false);
            world.boot->Run(7min);
            const std::uint32_t latest = world.boot->history.back().time;
            REQUIRE(world.files.files.count({Folder::State, "clock"}) == 1);
            world.files.files.erase({Folder::State, "clock"});
            world.Restart();
            CHECK(world.boot->app.GetCurrentState().clockMs / 1000 > latest);

            world.files.At(Folder::State, "clock").replace(7, 1, "x");
            world.Restart();
            CHECK(world.boot->app.GetCurrentState().clockMs / 1000 > latest);
            world.files.files[{Folder::Logs, "00041_other.csv"}] = "x";
            world.StartRun();
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");
            CHECK(world.GetLogNames().back() == "00042_test.csv");
        }

        TEST_CASE("Preferences take effect at once, are kept, and can't change control while heating")
        {
            World world;
            CHECK(world.boot->Preferences(R"({"MAX_Temperature":"140","Supply_Voltage":"120"})") == "");
            // The loaded limits apply to profiles from now on
            CHECK(world.boot->Send(TestClientEncoder::EncodeLoadCommand(1, "test")) != "");
            CHECK(world.boot->Preferences(R"({"MAX_Temperature":300})") == "");
            world.StartRun();

            CHECK(world.boot->Preferences(R"({"MAX_Temperature":400})") != "");
            CHECK(world.boot->Preferences(R"({"PID_Window":1})") != "");
            CHECK(world.boot->Preferences(R"({"Supply_Voltage":230})") == "");
            CHECK(world.boot->Get().state == State::ProfileRunning);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(5)) == "");

            // A loaded profile is checked against the new limits when it starts
            CHECK(world.boot->Preferences(R"({"MAX_Temperature":140})") == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeStartCommand(6)) != "");
            CHECK(world.boot->Preferences(R"({"MAX_Temperature":300,"WiFi_Password":"hidden99"})") == "");

            world.Restart();
            const auto* preferences = world.boot->Ask(TestClientEncoder::EncodeGetPreferencesRequest(7))->message_as_PreferencesResponse();
            REQUIRE(preferences != nullptr);
            const std::string json = preferences->json()->str();
            CHECK(json.find(R"("MAX_Temperature":300)") != std::string::npos);
            CHECK(json.find(R"("Supply_Voltage":230)") != std::string::npos);
            CHECK(json.find("hidden99") == std::string::npos);

            // The control loop uses them too
            world.furnace.readings.kilnTemp = 310.0F;
            world.boot->Run(200ms);
            CHECK(world.boot->Get().fault == FaultCode::KilnTooHot);
        }

        TEST_CASE("New limits keep the calibration, the place, and any fault")
        {
            World world;
            world.StartRun();
            world.boot->Run(9min);
            CHECK(world.boot->Send(TestClientEncoder::EncodeCalibrateCurrentCommand(1, 22.0F)) == "");
            world.furnace.readings.caseTemp = 90.0F;
            world.boot->Run(200ms);
            CHECK(world.boot->Preferences(R"({"PID_Kp":10})") == "");
            CHECK(world.boot->Get().fault == FaultCode::CaseTooHot);
            CHECK(world.boot->Get().calibration.factor == doctest::Approx(1.1F));
            CHECK(world.boot->Get().place.isInProgress);
        }

        TEST_CASE("The simulator adds its own part to the state")
        {
            struct Controls : ISimulatorControls
            {
                void AddState(FurnaceStateData& aState) const override { aState.isSimulator = true; }
                void SetTimeScale(float) override {}
                void PressButton(bool) override {}
                void SetLid(bool) override {}
                void SetInternet(bool) override {}
                void SetFault(::Furnace::SimulatedFault, bool) override {}
                void SetCondition(::Furnace::SimulatedCondition, float) override {}
            };
            World world;
            CHECK_FALSE(world.boot->app.GetCurrentState().isSimulator);
            Controls controls;
            const App::FurnaceApp simulated({world.files, world.boot->history, 10s, world.boot->transport, world.boot->systemInfo, world.boot->logger, &controls});
            CHECK(simulated.GetCurrentState().isSimulator);
        }

        TEST_CASE("If storage fails, the furnace still runs and says that saving failed")
        {
            World world;
            world.files.isWorking = false;
            CHECK(world.boot->Send(TestClientEncoder::EncodeSaveProfileRequest(1, "new", world.files.At(Folder::Profiles, "test.json").c_str())) != "");
            CHECK(world.boot->Preferences(R"({"PID_Kp":10})") != "");
            world.StartRun();
            REQUIRE(world.boot->RunUntil(State::ProfileCompleted, 2h));
            world.files.isWorking = true;
            CHECK(world.boot->Send(TestClientEncoder::EncodeSaveProfileRequest(1, "new", world.files.At(Folder::Profiles, "test.json").c_str())) == "");
            CHECK(world.files.Has(Folder::Profiles, "new.json"));
        }

        TEST_CASE("Firmware updates are refused unless the mode is Off")
        {
            World world;
            CHECK(world.boot->app.GetUpdateRefusal().empty());

            world.StartRun();
            CHECK_FALSE(world.boot->app.GetUpdateRefusal().empty());
            REQUIRE(world.boot->RunUntil(State::ProfileRunning, 1min));

            // Stop from outside the message handler. Nobody is waiting for the reply
            world.boot->transport.ClearSentMessages();
            CHECK(world.boot->app.Stop());
            world.boot->Run(200ms);
            CHECK(world.boot->Get().state == State::ProfileStopped);
            CHECK(world.boot->transport.GetSentMessages().empty());
            CHECK_FALSE(world.boot->app.GetUpdateRefusal().empty());
            for (int i = 0; i < 20; i++)
            {
                CHECK(world.boot->app.Stop());
                world.boot->Run(200ms);
            }

            CHECK(world.boot->Send(TestClientEncoder::EncodeSetModeCommand(1, ::Furnace::FurnaceMode::Manual)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeSetTempCommand(2, 100.0F)) == "");
            CHECK(world.boot->Get().state == State::ManualChecking);
            REQUIRE(world.boot->RunUntil(State::ManualHolding, 1min));

            world.furnace.readings.caseTemp = 90.0F;
            world.boot->Run(200ms);
            CHECK(world.boot->Get().state == State::Fault);
            CHECK_FALSE(world.boot->app.GetUpdateRefusal().empty());
        }

        TEST_CASE("Debug details and the temperature change are reported")
        {
            World world;
            const auto* info = world.boot->Ask(TestClientEncoder::EncodeGetDebugInfoRequest(1))->message_as_DebugInfoResponse();
            REQUIRE(info != nullptr);
            CHECK(info->json()->str() == R"({"VERSION":"test"})");
            world.StartRun();
            world.furnace.readings.kilnTemp = 20.0F;
            world.boot->Run(3min);
            CHECK(world.boot->app.GetCurrentState().tempChange > 100.0F);
            CHECK(world.boot->app.GetCurrentState().tempChange < 1000.0F);
        }

        TEST_CASE("A flush before a planned restart loses nothing")
        {
            World world;
            world.StartRun();
            world.boot->Run(25s);
            const Snapshot before = world.boot->Get();
            const auto points = world.boot->history.size();
            CHECK_FALSE(world.files.Has(Folder::Logs, "00001_test.csv"));
            world.boot->app.Flush();
            CHECK(world.files.Has(Folder::Logs, "00001_test.csv"));
            world.Restart();
            CHECK(world.boot->Get().place.elapsed == before.place.elapsed);
            CHECK(world.boot->history.size() >= points);
        }

        TEST_CASE("The intervals for saving the place and logging come from the preferences")
        {
            World world;
            CHECK(world.boot->Preferences(R"({"Run_Save_Interval":10,"LOG_Window":120})") == "");
            world.StartRun();
            const int before = world.files.writes["run-place"];
            world.boot->Run(5min);
            const int saves = world.files.writes["run-place"] - before;
            CHECK(saves >= 29);
            CHECK(saves <= 31);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(3)) == "");
            const std::string& log = world.files.At(Folder::Logs, "00001_test.csv");
            CHECK(Count(log, "\n") == 5); // The columns, start, 2 minutes, 4 minutes, and stop
        }

        TEST_CASE("A saved run gets its date in storage once the time is known")
        {
            World world(false);
            world.StartRun();
            world.boot->Run(6min);
            CHECK(world.boot->Send(TestClientEncoder::EncodeStopCommand(3)) == "");
            CHECK(world.boot->Send(TestClientEncoder::EncodeUnloadCommand(4)) == "");
            REQUIRE(world.files.Has(Folder::State, "last-runs"));
            const int before = world.files.writes["last-runs"];
            world.boot->app.SetInternetTime(world.timeMs);
            world.boot->Run(1s);
            CHECK(world.files.writes["last-runs"] == before + 1);
        }

        TEST_CASE("The temperature change is per hour, over at least 30 seconds, and ignores a missing reading")
        {
            World world;
            const auto getChange = [&world]() { return world.boot->app.GetCurrentState().tempChange; };
            const auto set = [&world](float aTemp) { world.furnace.readings.kilnTemp = aTemp; };
            set(100.0F);
            world.boot->Run(61s); // Long enough for the start to be forgotten
            CHECK(std::fabs(getChange()) < 50.0F); // It cools a little on its own
            for (int i = 1; i <= 120; ++i)
            {
                set(100.0F + static_cast<float>(i));
                world.boot->Run(1s);
                if (i > 60)
                {
                    CHECK(getChange() == doctest::Approx(3600.0F).epsilon(0.05));
                }
            }
            set(NAN);
            world.boot->Run(200ms);
            CHECK(std::isfinite(getChange()));
        }
    }
}
