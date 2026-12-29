#include <doctest/doctest.h>

#include "../Control/FakeFurnace.hpp"
#include "MemoryFileStore.hpp"
#include "Storage/ElementStore.hpp"
#include "Storage/HistoryStore.hpp"
#include "Storage/LastRunStore.hpp"
#include "Storage/ProfileStore.hpp"
#include "Storage/RunRecorder.hpp"
#include "Storage/SafetyRecorder.hpp"
#include "Storage/SafetyStorage.hpp"
#include "Text/Fields.hpp"
#include "mocks/RecordingLog.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using namespace Storage;
    using doctest::Approx;

    namespace
    {
        constexpr std::int64_t NOW_MS = 1798381800000; // 2026-12-27 14:30

        /// The stores on their own, so that a test decides exactly what each one is told
        struct Stores
        {
            RecordingLog log;
            MemoryFileStore files;
            Mailbox mailbox;
            FurnaceClock clock{files, log.logger};
            LogStore logs{files, log.logger};
            LastRunStore lastRuns{files, clock, log.logger};
            RunRecorder recorder{files, logs, lastRuns, clock, mailbox, log.logger};
            RunRecorder::Options options;
            Snapshot snapshot;

            Stores()
            {
                clock.Load(0U); // It starts at 600 seconds
                mailbox.PublishProfile(ControlFixture::TwoSegments());
                files.files[{Folder::Profiles, "test.json"}] = "{}";
                options.version = "9.9";
                options.voltage = 240.0F;
                recorder.SetOptions(options);
                snapshot.isValid = true;
                snapshot.isLidClosed = true;
                snapshot.readings.kilnTemp = 20.0F;
                snapshot.readings.caseTemp = 30.0F;
                snapshot.calibration.isCalibrated = true;
            }

            void StartRun()
            {
                snapshot.state = State::ProfileRunning;
                snapshot.profileName = "test.json";
                snapshot.profileNumber = 1U;
                snapshot.runNumber = 1U;
                snapshot.segment = 1U;
                snapshot.targetTemp = 100.0F;
                snapshot.place.isInProgress = true;
                recorder.Update(snapshot);
            }

            void StartHold()
            {
                snapshot.state = State::ManualHolding;
                ++snapshot.holdNumber;
                snapshot.targetTemp = 200.0F;
                recorder.Update(snapshot);
            }

            void Pass(Millis aTime, double aCharge = 0.0, double aPower = 0.0)
            {
                snapshot.totals.time += aTime;
                snapshot.totals.charge += aCharge;
                snapshot.totals.power += aPower;
                clock.Update(snapshot.totals.time);
                recorder.Update(snapshot);
            }

            void Enter(State aState)
            {
                snapshot.state = aState;
                recorder.Update(snapshot);
            }

            /// Change a saved file, and make its checksum right again
            void Replace(const char* aFile, const std::string& aFrom, const std::string& aTo)
            {
                std::string& text = files.At(Folder::State, aFile);
                const std::size_t at = text.find(aFrom);
                REQUIRE(at != std::string::npos);
                text.replace(at, aFrom.size(), aTo);
                text.erase(text.rfind('\n', text.size() - 2) + 1); // The checksum's line
                etl::string<8192> sealed(text.c_str());
                Text::Seal(sealed);
                text = sealed.c_str();
            }
        };

        constexpr const char* HEADER = "time,clock_s,event,segment,target_c,kiln_c,case_c,power_pct,average_a,kwh,place_s,waiting,firmware\n";
    }

    TEST_SUITE("Run logs")
    {
        TEST_CASE("Each row has the averages since the one before it")
        {
            Stores stores;
            stores.StartRun();
            stores.Pass(5s, 50.0, 100.0);
            stores.snapshot.place.charge = 15000.0; // 1 kWh at 240 V
            stores.snapshot.profileElapsed = 10s;
            stores.snapshot.readings.kilnTemp = 25.04F;
            stores.snapshot.isWaitingForTemperature = true;
            stores.Pass(5s, 100.0, 400.0);
            stores.snapshot.isWaitingForTemperature = false;
            stores.Pass(10s, 200.0, 800.0);
            stores.snapshot.segment = 2U;
            stores.Pass(500ms, 5.0, 50.0);
            stores.Enter(State::ProfileStopped);
            CHECK(stores.files.At(Folder::Logs, "00001_test.csv") == std::string(HEADER) +
                  ",600,start,1,100.0,20.0,30.0,0,0.0,0.000,0,0,9.9\n"
                  ",610,,1,100.0,25.0,30.0,50,15.0,1.000,10,1,\n"
                  ",620,,1,100.0,25.0,30.0,80,20.0,1.000,10,0,\n"
                  ",620,segment,2,100.0,25.0,30.0,100,10.0,1.000,10,0,\n"
                  ",620,stop,2,100.0,25.0,30.0,0,0.0,1.000,10,0,\n");
        }

        TEST_CASE("A hold's log has no place in a profile, and stays in one piece through a pause")
        {
            Stores stores;
            stores.clock.SetTime(NOW_MS, TimeSource::Internet);
            stores.StartHold();
            stores.snapshot.holdCharge = 15000.0;
            stores.Pass(10s, 100.0, 1000.0);
            stores.Enter(State::ManualPaused);
            stores.Enter(State::ManualChecking);
            stores.Enter(State::ManualHolding);
            stores.Enter(State::ManualIdle);
            CHECK(stores.files.At(Folder::Logs, "00001_manual.csv") == std::string(HEADER) +
                  "2026-12-27T14:30:00Z,600,start,0,200.0,20.0,30.0,0,0.0,0.000,,0,9.9\n"
                  "2026-12-27T14:30:10Z,610,,0,200.0,20.0,30.0,100,10.0,1.000,,0,\n"
                  "2026-12-27T14:30:10Z,610,lid open,0,200.0,20.0,30.0,0,0.0,1.000,,0,\n"
                  "2026-12-27T14:30:10Z,610,resume,0,200.0,20.0,30.0,0,0.0,1.000,,0,9.9\n"
                  "2026-12-27T14:30:10Z,610,stop,0,200.0,20.0,30.0,0,0.0,1.000,,0,\n");
            CHECK(stores.log.entries.empty());
        }

        TEST_CASE("Energy needs both the line voltage and a calibration, and a reading that isn't a number is left out")
        {
            for (const bool isCalibrated : {true, false})
            {
                Stores stores;
                stores.options.voltage = isCalibrated ? 0.0F : 240.0F;
                stores.recorder.SetOptions(stores.options);
                stores.snapshot.calibration.isCalibrated = isCalibrated;
                stores.snapshot.readings.kilnTemp = NAN;
                stores.StartRun();
                stores.Enter(State::ProfileCompleted);
                CHECK(stores.files.At(Folder::Logs, "00001_test.csv") == std::string(HEADER) +
                      ",600,start,1,100.0,,30.0,0,0.0,,0,0,9.9\n,600,completed,1,100.0,,30.0,0,0.0,,0,0,\n");
            }
        }

        TEST_CASE("An interval of 0 turns the logs off")
        {
            Stores stores;
            stores.options.rowInterval = 0ms;
            stores.recorder.SetOptions(stores.options);
            stores.StartRun();
            stores.Pass(1h);
            stores.Enter(State::ProfileStopped);
            FileList list;
            stores.files.List(Folder::Logs, list);
            CHECK(list.empty());
            CHECK(stores.log.entries.empty());
        }

        TEST_CASE("Rows are written every 5 minutes, and kept while storage fails, until there's no more room")
        {
            Stores stores;
            stores.options.rowInterval = 1min;
            stores.recorder.SetOptions(stores.options);
            stores.StartRun();
            stores.Pass(5min - 1ms);
            CHECK_FALSE(stores.files.Has(Folder::Logs, "00001_test.csv"));
            stores.files.isWorking = false;
            stores.Pass(1ms);
            CHECK(stores.log.Count("Can't write to the run log 00001_test.csv") == 1);
            stores.files.isWorking = true;
            stores.Pass(5min);
            const std::string& text = stores.files.At(Folder::Logs, "00001_test.csv");
            CHECK(text.rfind(std::string(HEADER) + ",600,start,", 0) == 0U);
            CHECK(text.find("\n899,") == std::string::npos);
            CHECK(text.find("\n,899,,1") != std::string::npos);
            CHECK(text.find("\n,1200,,1") != std::string::npos);

            stores.files.isWorking = false;
            for (int i = 0; i < 200; ++i)
            {
                stores.Pass(1min);
            }
            stores.files.isWorking = true;
            stores.Pass(5min);
            CHECK(text.find("\n,13500,,1") != std::string::npos); // The latest is there, and an older one isn't
            CHECK(text.find("\n,1260,,1") == std::string::npos);
        }

        TEST_CASE("A row only covers the time since its log began")
        {
            Stores stores;
            stores.Pass(1h, 36000.0, 180000.0);
            stores.StartHold();
            stores.Pass(10s, 100.0, 1000.0);
            stores.Enter(State::ManualIdle);
            CHECK(stores.files.At(Folder::Logs, "00001_manual.csv").find(",4210,,0,200.0,20.0,30.0,100,10.0,") != std::string::npos);
        }

        TEST_CASE("A new hold gets its own log")
        {
            Stores stores;
            stores.StartHold();
            stores.Enter(State::ManualIdle);
            stores.StartHold();
            stores.Enter(State::ManualIdle);
            CHECK(stores.files.Has(Folder::Logs, "00001_manual.csv"));
            CHECK(stores.files.At(Folder::Logs, "00002_manual.csv").find(",600,start,") != std::string::npos);
        }

        TEST_CASE("The 5 minutes start again after each write")
        {
            Stores stores;
            stores.StartRun();
            stores.Pass(5min);
            stores.Pass(1min);
            stores.files.At(Folder::Logs, "00001_test.csv") = "";
            stores.Pass(4min - 1ms);
            CHECK(stores.files.At(Folder::Logs, "00001_test.csv").empty());
            stores.Pass(1ms);
            CHECK_FALSE(stores.files.At(Folder::Logs, "00001_test.csv").empty());
        }
    }

    TEST_SUITE("Saved place")
    {
        TEST_CASE("Everything about the run comes back after a restart")
        {
            Stores stores;
            stores.StartRun();
            stores.Pass(20s);
            RunPlace& place = stores.snapshot.place;
            place.segment = 1U;
            place.elapsed = 123456ms;
            place.charge = 4500.0;
            place.runTime = 3661000ms;
            place.waitTime = 61000ms;
            place.isMoved = true;
            place.isEnded = true;
            stores.snapshot.readings.kilnTemp = 87.5F;
            stores.Enter(State::ProfileStopped);

            SavedRun run;
            RunRecorder after(stores.files, stores.logs, stores.lastRuns, stores.clock, stores.mailbox, stores.log.logger);
            after.Load(run);
            CHECK(run.profile.name == "test");
            CHECK(run.profile.segments.size() == 2U);
            CHECK(run.place.segment == 1U);
            CHECK(run.place.elapsed == 123456ms);
            CHECK(run.place.charge == Approx(4500.0));
            CHECK(run.place.runTime == 3661000ms);
            CHECK(run.place.waitTime == 61000ms);
            CHECK(run.place.isInProgress);
            CHECK(run.place.isMoved);
            CHECK(run.place.isEnded);
            CHECK(after.GetRestoredTemp().value() == Approx(87.5F));
            CHECK(stores.log.entries.empty());
        }

        TEST_CASE("A saved place that can't be right starts from the beginning, and says so")
        {
            for (const auto& [from, to] : {std::pair{"\nsegment = 1", "\nsegment = 2"}, std::pair{"elapsed_ms = 60000", "elapsed_ms = 900000"},
                                           std::pair{"elapsed_ms = 60000", "elapsed_ms = -1"}, std::pair{"profile = ", "profile = 1"},
                                           std::pair{"moved = 1", "moved = x"}})
            {
                const std::string change = to;
                CAPTURE(change);
                Stores stores;
                stores.StartRun();
                stores.snapshot.place.segment = 1U;
                stores.snapshot.place.elapsed = 1min;
                stores.snapshot.place.isMoved = true;
                stores.Enter(State::ProfileStopped);
                stores.Replace("run-place", from, to);
                SavedRun run;
                stores.recorder.Load(run);
                CHECK(run.profile.segments.size() == 2U);
                CHECK(run.place.segment == 0U);
                CHECK(run.place.elapsed == 0ms);
                CHECK_FALSE(run.place.isInProgress);
                CHECK_FALSE(run.place.isMoved);
                CHECK(stores.log.Count("The saved place doesn't fit the profile") == 1);
            }
        }

        TEST_CASE("The last millisecond of the first step is a place, and so is its beginning")
        {
            for (const Millis elapsed : {Millis(0), Millis(15min) - 1ms})
            {
                Stores stores;
                stores.StartRun();
                stores.snapshot.place.elapsed = elapsed;
                stores.Enter(State::ProfileStopped);
                SavedRun run;
                stores.recorder.Load(run);
                CHECK(run.place.isInProgress);
                CHECK(run.place.elapsed == elapsed);
                CHECK_FALSE(run.place.isEnded);
            }
        }

        TEST_CASE("Loading replaces whatever was there, even with nothing")
        {
            Stores stores;
            SavedRun run;
            run.profile = ControlFixture::TwoSegments();
            stores.recorder.Load(run);
            CHECK(run.profile.segments.empty());

            stores.StartRun();
            stores.files.At(Folder::State, "run-profile")[8] ^= 1;
            run.profile = ControlFixture::TwoSegments();
            stores.recorder.Load(run);
            CHECK(run.profile.segments.empty());
            CHECK(stores.log.Count("The saved profile is damaged") == 1);
        }

        TEST_CASE("Clearing the profile deletes what was saved, and says if it can't")
        {
            for (const bool isWorking : {true, false})
            {
                Stores stores;
                stores.StartRun();
                stores.Enter(State::ProfileStopped);
                REQUIRE(stores.files.Has(Folder::State, "run-place"));
                stores.files.isWorking = isWorking;
                stores.mailbox.PublishProfile(Furnace::Profile{});
                stores.snapshot.profileNumber = 2U;
                stores.snapshot.profileName.clear();
                stores.snapshot.place = RunPlace{};
                stores.Enter(State::ProfileEmpty);
                CHECK(stores.files.Has(Folder::State, "run-place") != isWorking);
                CHECK(stores.files.Has(Folder::State, "run-profile") != isWorking);
                CHECK(stores.log.Count("Can't delete run-place") == (isWorking ? 0 : 1));
                CHECK(stores.log.Count("Can't delete run-profile") == (isWorking ? 0 : 1));
            }
        }

        TEST_CASE("A flush saves the place while running, but not when nothing has changed")
        {
            Stores stores;
            stores.StartRun();
            const int running = stores.files.writes["run-place"];
            stores.recorder.Flush(stores.snapshot);
            CHECK(stores.files.writes["run-place"] == running + 1);
            stores.Enter(State::ProfileStopped);
            const int stopped = stores.files.writes["run-place"];
            stores.recorder.Flush(stores.snapshot);
            CHECK(stores.files.writes["run-place"] == stopped);
        }

        TEST_CASE("A failure to save is told once, and then tried again")
        {
            Stores stores;
            stores.StartRun();
            stores.files.isWorking = false;
            for (int i = 0; i < 5; ++i)
            {
                stores.Pass(1min);
            }
            CHECK(stores.log.Count("Can't save the run's place; still trying") == 1);
            stores.files.isWorking = true;
            stores.snapshot.place.elapsed = 4min;
            stores.Pass(1min);
            CHECK(stores.files.At(Folder::State, "run-place").find("elapsed_ms = 240000\n") != std::string::npos);

            Stores broken;
            broken.files.isWorking = false;
            broken.StartRun();
            CHECK(broken.log.Count("Can't save the loaded profile, so it won't survive a restart") == 1);
        }

        TEST_CASE("Start times count back from now, and each kind only has its own")
        {
            Stores stores;
            stores.clock.Update(10min);
            stores.clock.SetTime(NOW_MS, TimeSource::Internet);
            CHECK(stores.recorder.GetStartTimeMs(stores.snapshot) == 0);
            stores.snapshot.place.runTime = 1min;
            stores.snapshot.place.stoppedTime = 30s;
            stores.StartRun();
            CHECK(stores.recorder.GetStartTimeMs(stores.snapshot) == NOW_MS - 90000);

            stores.snapshot.holdTime = 20s;
            stores.snapshot.holdNumber = 1U;
            stores.Enter(State::ManualIdle);
            CHECK(stores.recorder.GetStartTimeMs(stores.snapshot) == 0);
            stores.StartHold();
            CHECK(stores.recorder.GetStartTimeMs(stores.snapshot) == NOW_MS - 20000);
        }

        TEST_CASE("Loading another profile forgets the restored temperature, and doesn't save a place")
        {
            Stores stores;
            stores.StartRun();
            stores.Enter(State::ProfileStopped);
            SavedRun run;
            RunRecorder after(stores.files, stores.logs, stores.lastRuns, stores.clock, stores.mailbox, stores.log.logger);
            after.Load(run);
            REQUIRE(after.GetRestoredTemp().has_value());
            Snapshot loaded = stores.snapshot;
            loaded.profileNumber = 2U;
            loaded.place = RunPlace{};
            after.Update(loaded);
            CHECK_FALSE(after.GetRestoredTemp().has_value());
            after.Flush(loaded);
            CHECK_FALSE(stores.files.Has(Folder::State, "run-place"));
        }

        TEST_CASE("A place still waiting to be saved isn't saved with the next profile")
        {
            Stores stores;
            stores.StartRun();
            stores.files.isWorking = false;
            stores.Enter(State::ProfileStopped);
            stores.files.isWorking = true;
            stores.snapshot.profileNumber = 2U;
            stores.snapshot.place = RunPlace{};
            stores.recorder.Update(stores.snapshot);
            stores.recorder.Flush(stores.snapshot);
            CHECK_FALSE(stores.files.Has(Folder::State, "run-place"));
        }

        TEST_CASE("The figures from the moment a run ends are the ones kept")
        {
            Stores stores;
            stores.StartRun();
            stores.snapshot.place.charge = 100.0;
            stores.Pass(10min);
            stores.snapshot.place.charge = 150.0;
            stores.snapshot.place.runTime = 11min;
            stores.snapshot.place.isInProgress = false;
            stores.clock.SetTime(NOW_MS, TimeSource::Internet);
            stores.Enter(State::ProfileCompleted);
            REQUIRE(stores.lastRuns.Find("test.json").has_value());
            CHECK(stores.lastRuns.Find("test.json")->charge == Approx(150.0));
            CHECK(stores.lastRuns.Find("test.json")->time == 11min);
            CHECK(stores.recorder.GetStartTimeMs(stores.snapshot) == NOW_MS - 600000);
            stores.Enter(State::ProfileReady);
            CHECK(stores.recorder.GetStartTimeMs(stores.snapshot) == 0);
        }

        TEST_CASE("A run that isn't resumed after a restart ended when its place was saved")
        {
            Stores stores;
            stores.StartRun();
            stores.Pass(20s);
            stores.Enter(State::ProfileStopped);
            RunRecorder after(stores.files, stores.logs, stores.lastRuns, stores.clock, stores.mailbox, stores.log.logger);
            SavedRun run;
            after.Load(run);
            stores.clock.Update(1h);
            after.Update(stores.snapshot);
            stores.snapshot.place.isEnded = true;
            after.Update(stores.snapshot);
            REQUIRE(stores.lastRuns.Find("test.json").has_value());
            CHECK(stores.lastRuns.Find("test.json")->end == 620U);
        }

        TEST_CASE("A flush writes the log's waiting rows")
        {
            Stores stores;
            stores.StartRun();
            stores.Pass(20s);
            CHECK_FALSE(stores.files.Has(Folder::Logs, "00001_test.csv"));
            stores.recorder.Flush(stores.snapshot);
            CHECK(stores.files.At(Folder::Logs, "00001_test.csv").find("\n,620,") != std::string::npos);
        }

        TEST_CASE("A run that starts while another is open keeps its own figures")
        {
            Stores stores;
            stores.StartRun();
            stores.snapshot.place.charge = 100.0;
            stores.snapshot.place.runTime = 10min;
            stores.Pass(10min);

            // One cycle later there's another run of another profile, and in the next it has ended
            stores.files.files[{Folder::Profiles, "other.json"}] = "{}";
            stores.snapshot.profileName = "other.json";
            stores.snapshot.profileNumber = 2U;
            stores.snapshot.runNumber = 2U;
            stores.snapshot.place.charge = 7.0;
            stores.snapshot.place.runTime = 3s;
            stores.snapshot.calibration.isCalibrated = false;
            stores.Pass(5s);
            stores.snapshot.runNumber = 3U;
            stores.snapshot.place = RunPlace{};
            stores.Pass(5s);

            const std::optional<LastRun> first = stores.lastRuns.Find("test.json");
            REQUIRE(first.has_value());
            CHECK(first->charge == Approx(100.0));
            CHECK(first->time == 10min);
            CHECK(first->end == 1200U);
            CHECK(first->isCurrentCalibrated);
            const std::optional<LastRun> second = stores.lastRuns.Find("other.json");
            REQUIRE(second.has_value());
            CHECK(second->charge == Approx(7.0));
            CHECK(second->time == 3s);
            CHECK(second->end == 1205U);
            CHECK_FALSE(second->isCurrentCalibrated);
        }
    }

    TEST_SUITE("Log files")
    {
        TEST_CASE("Low space deletes only as many of the oldest logs as it needs")
        {
            Stores stores;
            for (const char* name : {"00001_a.csv", "00002_b.csv", "00003_c.csv", "00004_d.csv"})
            {
                stores.files.files[{Folder::Logs, name}] = std::string(200, 'x');
            }
            const std::uint64_t used = stores.files.capacity - stores.files.GetSpace().free;
            // A quarter must be free, and it's 150 bytes short
            stores.files.capacity = ((used - 150U) * 4U) / 3U;
            REQUIRE(stores.logs.Append("00005_e.csv", "row\n", "00001_a.csv"));
            CHECK(stores.files.Has(Folder::Logs, "00001_a.csv")); // Asked for it to be kept
            CHECK_FALSE(stores.files.Has(Folder::Logs, "00002_b.csv"));
            CHECK(stores.files.Has(Folder::Logs, "00003_c.csv"));
            CHECK(stores.files.Has(Folder::Logs, "00004_d.csv"));
            CHECK(stores.log.Count("Deleted the oldest run log, 00002_b.csv") == 1);
        }

        TEST_CASE("Exactly a quarter free is enough")
        {
            Stores stores;
            stores.files.files[{Folder::Logs, "00001_a.csv"}] = std::string(200, 'x');
            const std::uint64_t used = stores.files.capacity - stores.files.GetSpace().free;
            const std::uint64_t padding = (3U - (used % 3U)) % 3U;
            stores.files.files[{Folder::State, "padding"}] = std::string(padding, 'x');
            stores.files.capacity = ((used + padding) / 3U) * 4U;
            REQUIRE(stores.logs.Append("00002_b.csv", "row\n", ""));
            CHECK(stores.files.Has(Folder::Logs, "00001_a.csv"));
        }

        TEST_CASE("At least one log is kept, and the log being written is never deleted")
        {
            Stores stores;
            stores.logs.SetLimit(0U);
            REQUIRE(stores.logs.Append("00001_a.csv", "1\n", ""));
            REQUIRE(stores.logs.Append("00002_b.csv", "2\n", ""));
            CHECK_FALSE(stores.files.Has(Folder::Logs, "00001_a.csv"));
            REQUIRE(stores.logs.Append("00002_b.csv", "3\n", ""));
            CHECK(stores.files.At(Folder::Logs, "00002_b.csv") == "2\n3\n");
        }

        TEST_CASE("The next number follows the highest, whatever else is there")
        {
            Stores stores;
            CHECK(stores.logs.GetNextNumber() == 1U);
            for (const char* name : {"00007_a.csv", "00003_b.csv", "99999.csv", "123456_c.csv", "notes_d.csv", "-0009_e.csv"})
            {
                stores.files.files[{Folder::Logs, name}] = "x";
            }
            CHECK(stores.logs.GetNextNumber() == 8U);
        }

        TEST_CASE("When a log began comes from its first row, or the clock if the date came later")
        {
            Stores stores;
            LogTime time("before");
            const auto getStart = [&stores, &time](const std::string& aText)
            {
                stores.files.files[{Folder::Logs, "00001_a.csv"}] = aText;
                time = "before";
                stores.logs.GetStart("00001_a.csv", stores.clock, time);
                return std::string(time.c_str());
            };
            const std::string header(HEADER);
            CHECK(getStart(header + "2026-01-02T03:04:05Z,700,start,") == "2026-01-02T03:04:05Z");
            CHECK(getStart(header + ",700,start,").empty());
            CHECK(getStart(header + "a time that is far too long to be one,700,").empty());
            stores.clock.SetTime(NOW_MS, TimeSource::Internet); // At 600 seconds
            CHECK(getStart(header + ",700,start,") == "2026-12-27T14:31:40Z");
            CHECK(getStart(header + "2026-01-02T03:04:05Z,x,start,") == "2026-01-02T03:04:05Z");
            CHECK(getStart(header + "2026-01-02T03:04:05Z,-1,start,") == "2026-01-02T03:04:05Z");
            CHECK(getStart(header + "2026-01-02T03:04:05Z,4294967296,start,") == "2026-01-02T03:04:05Z");
            time = "before";
            stores.logs.GetStart("00002_missing.csv", stores.clock, time);
            CHECK(time.empty());
        }

        TEST_CASE("Only names inside the folder can be read")
        {
            Stores stores;
            etl::string<16> text;
            for (const char* name : {"../a.csv", "a\\b.csv", ".csv", ".a.csv", "a.txt", "/a.csv"})
            {
                stores.files.files[{Folder::Logs, name}] = "secret";
                CHECK_FALSE(stores.logs.Read(name, 0U, text));
                CHECK_FALSE(stores.logs.GetSize(name).has_value());
            }
            stores.files.files[{Folder::Logs, "a.csv"}] = "rows";
            CHECK(stores.logs.Read("a.csv", 1U, text));
            CHECK(text == "ows");
        }

        TEST_CASE("The newest log counts towards the limit, and one being added to doesn't count twice")
        {
            Stores stores;
            stores.logs.SetLimit(2U);
            for (const char* name : {"00001_a.csv", "00002_b.csv", "00002_b.csv"})
            {
                REQUIRE(stores.logs.Append(name, "x\n", ""));
            }
            CHECK(stores.files.Has(Folder::Logs, "00001_a.csv"));
            REQUIRE(stores.logs.Append("00003_c.csv", "x\n", ""));
            CHECK_FALSE(stores.files.Has(Folder::Logs, "00001_a.csv"));
            CHECK(stores.files.Has(Folder::Logs, "00002_b.csv"));
        }
    }

    TEST_SUITE("Last runs")
    {
        LastRun MakeRun(std::uint32_t anEnd = 0U)
        {
            LastRun run;
            run.time = 65s;
            run.charge = 1234.56;
            run.end = anEnd;
            run.endTimeMs = 5000;
            run.isCurrentCalibrated = true;
            return run;
        }

        TEST_CASE("Every detail comes back, and a new run replaces the old one")
        {
            Stores stores;
            stores.files.files[{Folder::Profiles, "other.json"}] = "{}";
            stores.lastRuns.Set("other.json", MakeRun());
            stores.lastRuns.Set("test.json", MakeRun());
            LastRun run = MakeRun(601U);
            run.time = 99s;
            run.isCurrentCalibrated = false;
            stores.lastRuns.Set("test.json", run);
            CHECK(stores.lastRuns.Find("test.json")->time == 99s);

            LastRunStore after(stores.files, stores.clock, stores.log.logger);
            after.Load();
            after.Load(); // Twice must not list them twice
            const std::optional<LastRun> found = after.Find("test.json");
            REQUIRE(found.has_value());
            CHECK(found->time == 99s);
            CHECK(found->charge == Approx(1234.6).epsilon(0.00001));
            CHECK(found->end == 601U);
            CHECK(found->endTimeMs == 5000);
            CHECK_FALSE(found->isCurrentCalibrated);
            CHECK_FALSE(found->isEdited);
            CHECK(after.Find("other.json")->isCurrentCalibrated);
            CHECK_FALSE(after.Find("missing.json").has_value());
            CHECK(stores.files.At(Folder::State, "last-runs").find("test.json = 99000 1234.6 5000 0 0 601\n") != std::string::npos);
        }

        TEST_CASE("Dates are saved when the clock learns them, and only then")
        {
            Stores stores;
            stores.lastRuns.Set("test.json", MakeRun(610U));
            const int before = stores.files.writes["last-runs"];
            stores.lastRuns.UpdateDates();
            CHECK(stores.files.writes["last-runs"] == before);
            stores.clock.SetTime(NOW_MS, TimeSource::Internet);
            stores.lastRuns.UpdateDates();
            CHECK(stores.files.writes["last-runs"] == before + 1);
            CHECK(stores.files.At(Folder::State, "last-runs").find(" " + std::to_string(NOW_MS + 10000) + " ") != std::string::npos);
            stores.lastRuns.UpdateDates();
            CHECK(stores.files.writes["last-runs"] == before + 1);
        }

        TEST_CASE("A backup leaves out this controller's clock")
        {
            Stores stores;
            stores.lastRuns.Set("test.json", MakeRun(610U));
            const etl::string_view text = stores.lastRuns.Write();
            CHECK(std::string(text.begin(), text.end()).find("test.json = 65000 1234.6 5000 1 0 0\n") != std::string::npos);
        }

        TEST_CASE("There's always room for the newest, even if profiles were deleted some other way")
        {
            Stores stores;
            for (std::size_t i = 0; i <= MAX_PROFILES; ++i)
            {
                const std::string name = "p" + std::to_string(i) + ".json";
                stores.files.files[{Folder::Profiles, name}] = "{}";
                stores.lastRuns.Set(name.c_str(), MakeRun());
            }
            CHECK_FALSE(stores.lastRuns.Find("p0.json").has_value());
            CHECK(stores.lastRuns.Find("p1.json").has_value());
            CHECK(stores.lastRuns.Find(("p" + std::to_string(MAX_PROFILES) + ".json").c_str()).has_value());
        }

        TEST_CASE("Damaged data and failed saves are told")
        {
            Stores stores;
            stores.lastRuns.Set("test.json", MakeRun());
            stores.files.At(Folder::State, "last-runs")[10] = 'x';
            stores.lastRuns.Load();
            CHECK_FALSE(stores.lastRuns.Find("test.json").has_value());
            CHECK(stores.log.Count("The saved last runs are damaged") == 1);
            stores.files.isWorking = false;
            stores.lastRuns.Set("test.json", MakeRun());
            CHECK(stores.log.Count("Can't save the last run of each profile") == 1);
        }

        TEST_CASE("Editing and deleting a profile are saved, and only touch its own run")
        {
            Stores stores;
            stores.files.files[{Folder::Profiles, "other.json"}] = "{}";
            stores.lastRuns.Set("test.json", MakeRun());
            stores.lastRuns.Set("other.json", MakeRun());
            const int before = stores.files.writes["last-runs"];
            stores.lastRuns.MarkEdited("missing.json");
            stores.lastRuns.Remove("missing.json");
            CHECK(stores.files.writes["last-runs"] == before);

            stores.lastRuns.MarkEdited("test.json");
            LastRunStore after(stores.files, stores.clock, stores.log.logger);
            after.Load();
            CHECK(after.Find("test.json")->isEdited);
            CHECK_FALSE(after.Find("other.json")->isEdited);

            stores.lastRuns.Remove("test.json");
            after.Load();
            CHECK_FALSE(after.Find("test.json").has_value());
            CHECK(after.Find("other.json").has_value());
        }

        TEST_CASE("A run's date appears as soon as the clock learns it, and goes into a backup")
        {
            Stores stores;
            stores.lastRuns.Set("test.json", MakeRun(610U));
            stores.clock.SetTime(NOW_MS, TimeSource::Internet);
            CHECK(stores.lastRuns.Find("test.json")->endTimeMs == NOW_MS + 10000);
            const etl::string_view text = stores.lastRuns.Write();
            CHECK(std::string(text.begin(), text.end()).find(" " + std::to_string(NOW_MS + 10000) + " ") != std::string::npos);
        }

        TEST_CASE("Lines that can't be a run are skipped, and the rest are kept")
        {
            const std::string longName(100U, 'n');
            for (const std::string& line : {std::string("bad.json = 65000 1.5 5000 1 0"), std::string("bad.json = 65000 1.5 5000 1 0 -1"),
                                            std::string("bad.json = 65000 1.5 5000 1 0 4294967296"), std::string("bad.json = x 1.5 5000 1 0 0"),
                                            std::string("bad.json = 65000 x 5000 1 0 0"), std::string("bad.json = 65000 1.5 x 1 0 0"),
                                            std::string("bad.json = 65000 1.5 5000 x 0 0"), std::string("bad.json = 65000 1.5 5000 1 x 0"),
                                            longName + " = 65000 1.5 5000 1 0 0"})
            {
                CAPTURE(line);
                Stores stores;
                stores.lastRuns.Set("test.json", MakeRun());
                stores.Replace("last-runs", "test.json", line + "\ntest.json");
                stores.lastRuns.Load();
                CHECK(stores.lastRuns.Find("test.json").has_value());
                CHECK_FALSE(stores.lastRuns.Find("bad.json").has_value());
                const etl::string_view text = stores.lastRuns.Write();
                CHECK(std::count(text.begin(), text.end(), '\n') == 2); // The run, and the checksum
            }
        }

        TEST_CASE("The last clock second is still a time")
        {
            Stores stores;
            stores.lastRuns.Set("test.json", MakeRun(601U));
            stores.Replace("last-runs", " 601\n", " 4294967295\n");
            stores.lastRuns.Load();
            REQUIRE(stores.lastRuns.Find("test.json").has_value());
            CHECK(stores.lastRuns.Find("test.json")->end == 4294967295U);
        }
    }

    TEST_SUITE("Saved safety data")
    {
        SavedSafety Everything()
        {
            SavedSafety saved;
            FaultRecord& fault = saved.fault;
            fault.code = FaultCode::KilnThermocouple;
            fault.timeMs = NOW_MS;
            fault.state = State::ProfileRunning;
            fault.segment = 3U;
            fault.selfTestStep = 2U;
            fault.targetTemp = 850.5F;
            fault.readings.kilnTemp = 801.5F;
            fault.readings.caseTemp = 41.5F;
            fault.readings.current = 18.5F;
            fault.readings.kilnError = SensorError::ShortToGround;
            fault.readings.caseError = SensorError::ShortToSupply;
            fault.readings.isK1Closed = true;
            fault.readings.isK2Closed = true;
            fault.readings.ssr.isOn = true;
            fault.outputs.closeK1 = true;
            saved.calibration = Calibration{0.5F, 1.25F, 20.5F, true};
            return saved;
        }

        TEST_CASE("Every field comes back")
        {
            MemoryFileStore files;
            SafetyStorage storage(files);
            SavedSafety saved;
            CHECK(storage.Load(saved) == LoadResult::Nothing);
            REQUIRE(storage.Save(Everything()));
            REQUIRE(storage.Load(saved) == LoadResult::Loaded);
            const FaultRecord& fault = saved.fault;
            CHECK(fault.code == FaultCode::KilnThermocouple);
            CHECK(fault.timeMs == NOW_MS);
            CHECK(fault.state == State::ProfileRunning);
            CHECK(fault.segment == 3U);
            CHECK(fault.selfTestStep == 2U);
            CHECK(fault.targetTemp == 850.5F);
            CHECK(fault.readings.kilnTemp == 801.5F);
            CHECK(fault.readings.caseTemp == 41.5F);
            CHECK(fault.readings.current == 18.5F);
            CHECK(fault.readings.kilnError == SensorError::ShortToGround);
            CHECK(fault.readings.caseError == SensorError::ShortToSupply);
            CHECK(fault.readings.isK1Closed);
            CHECK(fault.readings.isK2Closed);
            CHECK(fault.readings.ssr.isOn);
            CHECK(fault.outputs.closeK1);
            CHECK(saved.calibration.zero == 0.5F);
            CHECK(saved.calibration.factor == 1.25F);
            CHECK(saved.calibration.normalCurrent == 20.5F);
            CHECK(saved.calibration.isCalibrated);
        }

        TEST_CASE("The last state is allowed, one past it is damage, and an unknown sensor error is none")
        {
            Stores stores;
            SafetyStorage storage(stores.files);
            SavedSafety faulted = Everything();
            faulted.fault.state = State::Fault;
            faulted.fault.readings.kilnTemp = NAN;
            faulted.fault.readings.caseTemp = INFINITY;
            faulted.fault.readings.current = NAN;
            REQUIRE(storage.Save(faulted));
            SavedSafety saved;
            REQUIRE(storage.Load(saved) == LoadResult::Loaded);
            CHECK(saved.fault.state == State::Fault);
            CHECK(saved.fault.readings.kilnTemp == 0.0F);
            CHECK(saved.fault.readings.caseTemp == 0.0F);
            CHECK(saved.fault.readings.current == 0.0F);

            const auto last = static_cast<int>(State::Fault);
            stores.Replace("safety", "kiln_sensor_error = 2", "kiln_sensor_error = 9");
            REQUIRE(storage.Load(saved) == LoadResult::Loaded);
            CHECK(saved.fault.readings.kilnError == SensorError::None);
            stores.Replace("safety", "\nstate = " + std::to_string(last), "\nstate = " + std::to_string(last + 1));
            CHECK(storage.Load(saved) == LoadResult::Damaged);
        }

        TEST_CASE("The log tells of each fault, what followed it, failed checks, and clearing, once each")
        {
            Stores stores;
            SafetyStorage storage(stores.files);
            SafetyRecorder recorder(storage, stores.log.logger);
            (void)recorder.Load();
            Snapshot& snapshot = stores.snapshot;
            const auto update = [&recorder, &snapshot]()
            {
                recorder.Update(snapshot, NOW_MS);
                recorder.Update(snapshot, NOW_MS);
            };
            update();
            const std::size_t atFirst = stores.log.entries.size();
            CHECK(atFirst == 0U);
            snapshot.fault = FaultCode::CaseTooHot;
            snapshot.faultRecord = Everything().fault;
            snapshot.faultRecord.code = FaultCode::CaseTooHot;
            update();
            REQUIRE(stores.log.entries.size() == 1U);
            CHECK(stores.log.entries[0].level == Log::LogLevel::Error);
            CHECK(stores.log.entries[0].text.rfind("Fault 103 ", 0) == 0U);
            CHECK(stores.log.Count("kiln 801.5 C, case 41.5 C, target 850.5 C, 18.5 A") == 1);
            snapshot.followingFault = FaultCode::K2DidNotOpen;
            update();
            CHECK(stores.log.Count("Followed by fault 403 ") == 1);
            snapshot.failedSsrChecks = 2U;
            snapshot.readings.current = 1.5F;
            update();
            CHECK(stores.log.Count("SSR check failed: 1.5 A (2 failed since startup)") == 1);
            snapshot.fault = FaultCode::None;
            snapshot.followingFault = FaultCode::None;
            update();
            CHECK(stores.log.Count("Fault cleared") == 1);
            CHECK(stores.log.entries.size() == 4U);
        }

        TEST_CASE("Each part of a calibration is saved when it changes, and a small error in it isn't a change")
        {
            struct Case
            {
                void (*change)(Calibration&);
                int saves;
            };
            for (const Case& item : {Case{[](Calibration& c) { c.isCalibrated = false; }, 1}, Case{[](Calibration& c) { c.factor = 1.3F; }, 1},
                                     Case{[](Calibration& c) { c.normalCurrent = 0.0F; }, 1}, Case{[](Calibration& c) { c.factor += 0.00005F; }, 0},
                                     Case{[](Calibration& c) { c.zero = 1.0F; }, 0}})
            {
                Stores stores;
                SafetyStorage storage(stores.files);
                SavedSafety saved = Everything();
                saved.fault.code = FaultCode::None;
                REQUIRE(storage.Save(saved));
                SafetyRecorder recorder(storage, stores.log.logger);
                stores.snapshot.calibration = recorder.Load().calibration;
                item.change(stores.snapshot.calibration);
                recorder.Update(stores.snapshot, NOW_MS);
                CHECK(stores.files.writes["safety"] == 1 + item.saves);
            }
        }

        TEST_CASE("A failure to save is told once")
        {
            Stores stores;
            SafetyStorage storage(stores.files);
            SafetyRecorder recorder(storage, stores.log.logger);
            stores.files.isWorking = false;
            stores.snapshot.fault = FaultCode::CaseTooHot;
            for (int i = 0; i < 3; ++i)
            {
                recorder.Update(stores.snapshot, NOW_MS);
            }
            CHECK(stores.log.Count("Can't save the fault and calibration; still trying") == 1);
        }

        TEST_CASE("Loading again keeps what was loaded before when there's nothing, and damage is a fault")
        {
            Stores stores;
            SafetyStorage storage(stores.files);
            REQUIRE(storage.Save(Everything()));
            SafetyRecorder recorder(storage, stores.log.logger);
            CHECK(recorder.Load().fault.code == FaultCode::KilnThermocouple);
            const std::string good = stores.files.At(Folder::State, "safety");

            stores.files.files.erase({Folder::State, "safety"});
            CHECK(recorder.Load().fault.code == FaultCode::KilnThermocouple);
            CHECK(recorder.Load().calibration.factor == 1.25F);

            stores.files.files[{Folder::State, "safety"}] = good;
            stores.files.At(Folder::State, "safety")[10] ^= 1;
            const SavedSafety damaged = recorder.Load();
            CHECK(damaged.fault.code == FaultCode::SavedDataDamaged);
            CHECK(damaged.calibration.factor == 1.25F);
        }

        TEST_CASE("Nothing is saved from a snapshot that isn't valid, and clearing a fault forgets its details")
        {
            Stores stores;
            SafetyStorage storage(stores.files);
            SafetyRecorder recorder(storage, stores.log.logger);
            stores.snapshot.fault = FaultCode::CaseTooHot;
            stores.snapshot.faultRecord = Everything().fault;
            stores.snapshot.isValid = false;
            recorder.Update(stores.snapshot, NOW_MS);
            CHECK(stores.files.writes["safety"] == 0);
            stores.snapshot.isValid = true;
            recorder.Update(stores.snapshot, NOW_MS + 5);
            SavedSafety saved;
            REQUIRE(storage.Load(saved) == LoadResult::Loaded);
            CHECK(saved.fault.code == FaultCode::CaseTooHot);
            CHECK(saved.fault.timeMs == NOW_MS + 5);
            CHECK(saved.fault.targetTemp == 850.5F);
            stores.snapshot.fault = FaultCode::None;
            recorder.Update(stores.snapshot, NOW_MS);
            REQUIRE(storage.Load(saved) == LoadResult::Loaded);
            CHECK(saved.fault.code == FaultCode::None);
            CHECK(saved.fault.targetTemp == 0.0F);
        }
    }

    TEST_SUITE("Furnace clock")
    {
        TEST_CASE("The limits of a believable date are 2026 and 2100")
        {
            constexpr std::int64_t FIRST = 1767225600000;
            constexpr std::int64_t LAST = 4102444800000;
            for (const auto& [time, isSet] : {std::pair{FIRST - 1, false}, std::pair{FIRST, true}, std::pair{LAST, true}, std::pair{LAST + 1, false}})
            {
                Stores stores;
                stores.clock.SetTime(time, TimeSource::Browser);
                CHECK((stores.clock.GetTimeMs() == time) == isSet);
                CHECK((stores.clock.GetSource() == TimeSource::Browser) == isSet);
            }
        }

        TEST_CASE("Small corrections aren't saved, but a change of a second is")
        {
            Stores stores;
            stores.clock.SetTime(NOW_MS, TimeSource::Internet);
            const int before = stores.files.writes["clock"];
            stores.clock.SetTime(NOW_MS + 999, TimeSource::Internet);
            CHECK(stores.files.writes["clock"] == before);
            CHECK(stores.clock.GetTimeMs() == NOW_MS);
            stores.clock.SetTime(NOW_MS - 1000, TimeSource::Internet);
            CHECK(stores.files.writes["clock"] == before + 1);
            CHECK(stores.clock.GetTimeMs() == NOW_MS - 1000);
        }

        TEST_CASE("Damaged dates and failed saves are told")
        {
            Stores stores;
            CHECK(stores.log.entries.empty());
            stores.files.At(Folder::State, "clock")[8] ^= 1;
            stores.files.isWorking = false;
            stores.clock.Load(5000U);
            CHECK(stores.log.Count("The saved dates are damaged") == 1);
            CHECK(stores.log.Count("Can't save the date, so it will be lost after a restart") == 1);
            CHECK(stores.clock.GetSeconds() == 5600U);
        }

        TEST_CASE("The oldest startup is forgotten once the list is full, and the rest are kept")
        {
            Stores stores;
            for (std::size_t i = 0; i < FurnaceClock::MAX_STARTUPS + 3U; ++i)
            {
                stores.clock.SetTime(NOW_MS + static_cast<std::int64_t>(i) * 1000000, TimeSource::Internet);
                stores.clock.Load(0U);
            }
            const FurnaceClock::Startups& startups = stores.clock.GetStartups();
            CHECK(startups.size() == FurnaceClock::MAX_STARTUPS);
            CHECK(startups.front().start == 600U * 5U);
            CHECK(startups.back().start == 600U * (FurnaceClock::MAX_STARTUPS + 4U));
            CHECK(startups.front().zeroMs != 0);
            CHECK(stores.log.entries.empty());
        }

        TEST_CASE("Each change of the date is counted, so that pages know to ask again")
        {
            Stores stores;
            const auto before = stores.clock.GetChangeNumber();
            stores.clock.SetTime(NOW_MS, TimeSource::Internet);
            CHECK(stores.clock.GetChangeNumber() == before + 1U);
            stores.clock.SetTime(NOW_MS + 1, TimeSource::Internet);
            CHECK(stores.clock.GetChangeNumber() == before + 1U);
            stores.clock.SetTime(NOW_MS + 5000, TimeSource::Internet);
            CHECK(stores.clock.GetChangeNumber() == before + 2U);
        }

        TEST_CASE("Saved startups that can't be right are left out")
        {
            for (const auto& [start, isKept] : {std::pair{"-1", false}, std::pair{"4294967296", false}, std::pair{"x", false}, std::pair{"0", true}, std::pair{"599", true}})
            {
                const std::string value = start;
                CAPTURE(value);
                Stores stores;
                stores.Replace("clock", "= 600\n", "= " + value + "\n");
                stores.clock.Load(0U);
                CHECK(stores.clock.GetStartups().size() == (isKept ? 2U : 1U));
            }
        }
    }

    TEST_SUITE("History files")
    {
        struct HistoryFixture
        {
            Stores stores;
            etl::circular_buffer<HistoryPoint, 10> buffer;
            HistoryStore history{stores.files, buffer, 10s, stores.log.logger};
            std::uint32_t time = 0U;

            void Add(int aCount = 1)
            {
                for (int i = 0; i < aCount; ++i)
                {
                    stores.snapshot.totals.time += 10s;
                    history.Update(stores.snapshot, ++time);
                }
            }

            [[nodiscard]] long Rows(const char* aFile) const
            {
                const auto file = stores.files.files.find({Folder::State, aFile});
                return file == stores.files.files.end() ? 0 : std::count(file->second.begin(), file->second.end(), '\n');
            }
        };

        TEST_CASE("Each point has the averages since the last, and stays inside what it can hold")
        {
            HistoryFixture fixture;
            Snapshot& snapshot = fixture.stores.snapshot;
            snapshot.readings.kilnTemp = 5000.0F;
            snapshot.readings.caseTemp = NAN;
            snapshot.hasTarget = true;
            snapshot.targetTemp = -5000.0F;
            snapshot.totals.charge = 155.0;
            snapshot.totals.power = 1200.0;
            fixture.Add();
            CHECK(fixture.buffer.back().kilnTemp == 32000);
            CHECK(fixture.buffer.back().targetTemp == -32000);
            CHECK(fixture.buffer.back().caseTemp == 0);
            CHECK(fixture.buffer.back().current == 155);
            CHECK(fixture.buffer.back().power == 100U);
            snapshot.hasTarget = false;
            fixture.Add();
            CHECK(fixture.buffer.back().targetTemp == 0);
            CHECK(fixture.buffer.back().current == 0);
            CHECK(fixture.buffer.back().power == 0U);
        }

        TEST_CASE("Points are written every 5 minutes")
        {
            HistoryFixture fixture;
            fixture.Add(29);
            CHECK(fixture.stores.files.writes["history-0"] == 0);
            fixture.Add(1);
            CHECK(fixture.stores.files.writes["history-0"] == 1);
            fixture.history.Flush(); // Nothing is waiting
            CHECK(fixture.stores.files.writes["history-0"] == 1);
            fixture.Add(29);
            CHECK(fixture.stores.files.writes["history-1"] == 0);
            fixture.Add(1);
            CHECK(fixture.stores.files.writes["history-1"] == 1);
        }

        TEST_CASE("Each file holds half of the buffer, and a restart carries on filling the same one")
        {
            HistoryFixture fixture;
            for (int i = 0; i < 3; ++i)
            {
                fixture.Add();
                fixture.history.Flush();
            }
            etl::circular_buffer<HistoryPoint, 10> buffer;
            HistoryStore after(fixture.stores.files, buffer, 10s, fixture.stores.log.logger);
            after.Load();
            CHECK(buffer.size() == 3U);
            for (int i = 0; i < 4; ++i)
            {
                fixture.stores.snapshot.totals.time += 10s;
                after.Update(fixture.stores.snapshot, ++fixture.time);
                after.Flush();
            }
            CHECK(fixture.Rows("history-0") == 5);
            CHECK(fixture.Rows("history-1") == 2);
            CHECK(fixture.stores.log.entries.empty());
        }

        TEST_CASE("After a restart the files are read oldest first, whichever one that is")
        {
            for (int count = 1; count <= 40; ++count)
            {
                CAPTURE(count);
                HistoryFixture fixture;
                for (int i = 0; i < count; ++i)
                {
                    fixture.Add();
                    fixture.history.Flush();
                }
                etl::circular_buffer<HistoryPoint, 10> buffer;
                HistoryStore after(fixture.stores.files, buffer, 10s, fixture.stores.log.logger);
                after.Load();
                REQUIRE(buffer.size() == static_cast<std::size_t>(std::min(count, 10)));
                CHECK(buffer.front().time == static_cast<std::uint32_t>(std::max(count - 9, 1)));
                CHECK(buffer.back().time == static_cast<std::uint32_t>(count));

                // The next points go after the latest, not over it
                fixture.stores.snapshot.totals.time += 10s;
                after.Update(fixture.stores.snapshot, ++fixture.time);
                after.Flush();
                etl::circular_buffer<HistoryPoint, 10> again;
                HistoryStore third(fixture.stores.files, again, 10s, fixture.stores.log.logger);
                third.Load();
                CHECK(again.size() == static_cast<std::size_t>(std::min(count + 1, 10)));
                CHECK(again.back().time == static_cast<std::uint32_t>(count) + 1U);
            }
        }

        TEST_CASE("A second point for the same time is left out, and averages are over the time that passed")
        {
            HistoryFixture fixture;
            fixture.Add();
            --fixture.time;
            fixture.Add();
            CHECK(fixture.buffer.size() == 1U);
            fixture.stores.snapshot.totals.time += 10s;
            fixture.stores.snapshot.totals.charge += 100.0;
            fixture.stores.snapshot.totals.power += 1000.0;
            fixture.Add(); // 20 seconds since the last
            CHECK(fixture.buffer.back().current == 50);
            CHECK(fixture.buffer.back().power == 50U);
        }

        TEST_CASE("The clock starts at 0 without history, and a failed save is told")
        {
            HistoryFixture fixture;
            CHECK(fixture.history.GetLatest() == 0U);
            fixture.Add();
            fixture.stores.files.isWorking = false;
            fixture.history.Flush();
            CHECK(fixture.stores.log.Count("Can't save the history") == 1);
        }

        TEST_CASE("Flags and numbers that can't be right aren't points")
        {
            HistoryFixture fixture;
            fixture.stores.files.files[{Folder::State, "history-0"}] =
                "1,200,0,300,0,0,0,0,0,0\n2,200,0,300,0,0,0,2,0,0\n3,40000,0,300,0,0,0,0,0,0\n4,200,0,300,0,256,0,0,0,0\n"
                "5,200,0,300,0,0,0,0,0\n-6,200,0,300,0,0,0,0,0,0\n7,-32768,32767,300,0,255,4294967295,1,1,1\n";
            fixture.history.Load();
            REQUIRE(fixture.buffer.size() == 2U);
            CHECK(fixture.buffer.front().time == 1U);
            const HistoryPoint& last = fixture.buffer.back();
            CHECK(last.time == 7U);
            CHECK(last.kilnTemp == std::numeric_limits<std::int16_t>::min());
            CHECK(last.targetTemp == std::numeric_limits<std::int16_t>::max());
            CHECK(last.power == 255U);
            CHECK(last.place == std::numeric_limits<std::uint32_t>::max());
            CHECK(last.hasPlace);
            CHECK(last.isWaiting);
            CHECK(last.isLidOpen);
        }

        TEST_CASE("A page has the points after a time, up to its limit")
        {
            HistoryFixture fixture;
            fixture.Add(6);
            HistoryPage page;
            CHECK(fixture.history.Read(2U, 3U, page));
            REQUIRE(page.size() == 3U);
            CHECK(page.front().time == 3U);
            CHECK_FALSE(fixture.history.Read(2U, 4U, page));
            CHECK(page.size() == 4U);
            CHECK_FALSE(fixture.history.Read(0U, 0U, page)); // No limit
            CHECK(page.size() == 6U);
        }
    }

    TEST_SUITE("Element current files")
    {
        ElementReport Aged(ElementStore& aStore)
        {
            ElementReport report;
            for (int i = 0; i < 5; ++i)
            {
                report.runDrift = -0.12F;
                ++report.runNumber;
                ++report.changeNumber;
                aStore.Update(report);
            }
            return report;
        }

        TEST_CASE("Dismissing is saved at once, and learning again forgets the runs")
        {
            Stores stores;
            ElementStore store(stores.files, stores.log.logger);
            ElementReport report = Aged(store);
            REQUIRE(store.GetNotice() == -10);
            store.Dismiss();
            ElementStore after(stores.files, stores.log.logger);
            (void)after.Load();
            CHECK(after.GetNotice() == 0);

            ++report.restartNumber;
            ++report.changeNumber;
            store.Update(report);
            CHECK(stores.files.At(Folder::State, "elements").find("run_count = 0\n") != std::string::npos);
            CHECK(stores.files.At(Folder::State, "elements").find("dismissed_percent = 0\n") != std::string::npos);
        }

        TEST_CASE("A backup's currents must all be possible")
        {
            Stores stores;
            ElementStore store(stores.files, stores.log.logger);
            ElementReport report;
            report.bands.at(3) = ElementBand{20.5F, 21.5F};
            ++report.changeNumber;
            store.Update(report);
            const auto read = [&stores, &store](ElementBands& someBands)
            {
                return store.Read(etl::string_view(stores.files.At(Folder::State, "elements").c_str()), someBands);
            };
            ElementBands bands{};
            CHECK(read(bands));
            CHECK(bands.at(3).current == 20.5F);
            CHECK(bands.at(3).reference == 21.5F);
            for (const auto& [from, to] : {std::pair{"current_3 = 20.5", "current_3 = -0.5"}, std::pair{"reference_3 = 21.5", "reference_3 = -1.5"},
                                           std::pair{"dismissed_percent = 0", "dismissed_percent = 1001"}, std::pair{"dismissed_percent = 0", "dismissed_percent = -1001"}})
            {
                const std::string before = stores.files.At(Folder::State, "elements");
                stores.Replace("elements", from, to);
                CHECK_FALSE(read(bands));
                stores.files.At(Folder::State, "elements") = before;
            }
            stores.Replace("elements", "dismissed_percent = 0", "dismissed_percent = 1000");
            CHECK(read(bands));
        }

        TEST_CASE("Damage and failed saves are told once")
        {
            Stores stores;
            ElementStore store(stores.files, stores.log.logger);
            stores.files.isWorking = false;
            (void)Aged(store);
            CHECK(stores.log.Count("Can't save the element current; still trying") == 1);
            stores.files.files[{Folder::State, "elements"}] = "x=1\n";
            (void)store.Load();
            CHECK(stores.log.Count("The saved element current is damaged") == 1);
        }
    }

    TEST_SUITE("Whole files")
    {
        TEST_CASE("A file that just fits is read, and a larger or missing one isn't")
        {
            MemoryFileStore files;
            files.files[{Folder::State, "fits"}] = "12345678";
            files.files[{Folder::State, "large"}] = "123456789";
            etl::string<8> text;
            CHECK(ReadAll(files, Folder::State, "fits", text));
            CHECK(text == "12345678");
            CHECK_FALSE(ReadAll(files, Folder::State, "large", text));
            CHECK_FALSE(ReadAll(files, Folder::State, "missing", text));
        }
    }
}
