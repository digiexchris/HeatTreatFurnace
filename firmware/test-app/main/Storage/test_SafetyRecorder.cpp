#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>
#include "../Control/FakeFurnace.hpp"
#include "Storage/SafetyRecorder.hpp"
#include "mocks/LogBackend.hpp"

namespace HeatTreatFurnace::Test
{
    using namespace std::chrono_literals;
    using Storage::LoadResult;
    using trompeloeil::_;

    namespace
    {
        struct FakeStorage : Storage::ISafetyStorage
        {
            LoadResult state = LoadResult::Nothing;
            SavedSafety data;
            bool isWorking = true;
            int saves = 0;

            LoadResult Load(SavedSafety& aSaved) override
            {
                aSaved = (state == LoadResult::Loaded) ? data : aSaved;
                return state;
            }

            bool Save(const SavedSafety& aSaved) override
            {
                ++saves;
                data = isWorking ? aSaved : data;
                state = isWorking ? LoadResult::Loaded : state;
                return isWorking;
            }
        };

        /// One power-up of the furnace, using storage that outlives it
        struct Boot
        {
            MockLogBackend backend{Log::LogLevel::None};
            std::unique_ptr<trompeloeil::expectation> allowLog = NAMED_ALLOW_CALL(backend, WriteLog(_, _, _));
            Log::LogService logger{&backend};
            Storage::SafetyRecorder recorder;
            FakeFurnace furnace;
            Mailbox mailbox;
            ControlLoop loop{furnace, mailbox, ControlConfig{}, ControlFixture::MakePid()};

            explicit Boot(FakeStorage& aStorage)
                : recorder(aStorage, logger)
            {
                loop.Restore(recorder.Load());
                recorder.Update(mailbox.GetSnapshot(), 0); // Before the first cycle, which must not lose the fault
            }

            Snapshot Run(int aCycles = 1)
            {
                for (int i = 0; i < aCycles; ++i)
                {
                    loop.Cycle(100ms);
                    recorder.Update(mailbox.GetSnapshot(), 1234);
                    furnace.Advance(100ms);
                }
                return mailbox.GetSnapshot();
            }

            Result Send(CommandId anId, float aTemp = 0.0F)
            {
                Command command;
                command.id = anId;
                command.targetTemp = aTemp;
                REQUIRE(mailbox.Submit(command));
                Run();
                Reply reply;
                REQUIRE(mailbox.TakeReply(reply));
                return reply.result;
            }
        };
    }

    TEST_SUITE("Saved faults")
    {
        TEST_CASE("A fault survives a reboot with its details, and blocks heating until cleared")
        {
            FakeStorage storage;
            {
                Boot boot(storage);
                boot.Run();
                boot.furnace.PressOn();
                boot.Run();
                REQUIRE(boot.Send(CommandId::SelectManual) == Result::Accepted);
                REQUIRE(boot.Send(CommandId::SetTemp, 200.0F) == Result::Accepted);
                boot.Run(100);
                CHECK(storage.saves == 0);
                boot.furnace.readings.caseTemp = 90.0F;
                boot.Run(50);
                CHECK(storage.saves == 1);
            }
            CHECK(storage.data.fault.code == FaultCode::CaseTooHot);
            CHECK(storage.data.fault.state == State::ManualHolding);
            CHECK(storage.data.fault.readings.caseTemp == doctest::Approx(90.0F));
            CHECK(storage.data.fault.targetTemp == doctest::Approx(200.0F));
            CHECK(storage.data.fault.outputs.closeK1);
            CHECK(storage.data.fault.timeMs == 1234);

            Boot boot(storage);
            const Snapshot snapshot = boot.Run(10);
            CHECK(storage.saves == 1); // Nothing changed, so nothing was written
            CHECK(snapshot.state == State::Fault);
            CHECK(snapshot.fault == FaultCode::CaseTooHot);
            CHECK(snapshot.faultRecord.state == State::ManualHolding);
            CHECK_FALSE(boot.furnace.k2Hold);
            CHECK(boot.Send(CommandId::ClearFault) == Result::Accepted);
            CHECK(storage.data.fault.code == FaultCode::None);

            Boot after(storage);
            CHECK(after.Run().state == State::Off);
        }

        TEST_CASE("Damaged data is a fault that can be cleared")
        {
            FakeStorage storage;
            storage.state = LoadResult::Damaged;
            Boot boot(storage);
            CHECK(boot.Run().fault == FaultCode::SavedDataDamaged);
            CHECK(boot.Send(CommandId::ClearFault) == Result::Accepted);
            Boot after(storage);
            CHECK(after.Run().state == State::Off);
        }

        TEST_CASE("A failed write is tried again")
        {
            FakeStorage storage;
            storage.isWorking = false;
            Boot boot(storage);
            boot.furnace.readings.caseTemp = 90.0F;
            boot.Run(3);
            CHECK(storage.state == LoadResult::Nothing);
            storage.isWorking = true;
            boot.Run();
            CHECK(storage.data.fault.code == FaultCode::CaseTooHot);
        }

        TEST_CASE("Calibration survives a reboot, and an impossible one is ignored")
        {
            FakeStorage storage;
            {
                Boot boot(storage);
                boot.furnace.readings.kilnTemp = 300.0F;
                boot.furnace.sensorGain = 0.8F;
                boot.Run();
                boot.furnace.PressOn();
                boot.Run();
                boot.Send(CommandId::SelectManual);
                boot.Send(CommandId::SetTemp, 900.0F);
                boot.Run(120);
                Command command;
                command.id = CommandId::CalibrateCurrent;
                command.current = 20.0F;
                REQUIRE(boot.mailbox.Submit(command));
                boot.Run(5);
            }
            CHECK(storage.saves == 1);
            Boot boot(storage);
            CHECK(boot.Run().calibration.isCalibrated);
            CHECK(boot.Run().calibration.factor == doctest::Approx(1.25F));

            storage.data.calibration.factor = 50.0F;
            Boot bad(storage);
            CHECK_FALSE(bad.Run().calibration.isCalibrated);
        }
    }
}
