#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>
#include "Communication/FurnaceMessageHandler.hpp"
#include "Communication/Generated/furnace_generated.h"
#include "../Control/FakeFurnace.hpp"
#include "mocks/MockTransport.hpp"
#include "mocks/MockStateProvider.hpp"
#include "../Storage/MemoryFileStore.hpp"
#include "Storage/CalibrationText.hpp"
#include "TestClientEncoder.hpp"
#include "mocks/LogBackend.hpp"
#include <cstring>
#include <optional>
#include <set>
#include <string>

namespace HeatTreatFurnace::Test
{
    using namespace HeatTreatFurnace::Communication;
    using trompeloeil::_;

    struct FakeSimulatorControls : ISimulatorControls
    {
        float timeScale = 0.0F;
        std::optional<bool> button;
        std::optional<::Furnace::SimulatedFault> fault;

        void AddState(FurnaceStateData& aState) const override { aState.isSimulator = true; }
        void SetTimeScale(float aScale) override { timeScale = aScale; }
        void PressButton(bool anIsOn) override { button = anIsOn; }
        void SetLid(bool anIsOpen) override
        {
            isLidOpen = anIsOpen;
        }

        void SetInternet(bool anIsConnected) override { hasInternet = anIsConnected; }

        bool isLidOpen = false;
        void SetCondition(::Furnace::SimulatedCondition aCondition, float aValue) override { condition = {aCondition, aValue}; }

        bool hasInternet = false;
        std::pair<::Furnace::SimulatedCondition, float> condition;
        void SetFault(::Furnace::SimulatedFault aFault, bool anIsActive) override { fault = anIsActive ? std::optional(aFault) : std::nullopt; }
    };

    struct FakeDebugInfo : ISystemInfo
    {
        void WriteJson(etl::istring& aJson) override { aJson = "{}"; }
        [[nodiscard]] const char* GetVersion() const override { return "test"; }
    };

    /// The handler connected to a real control loop and a fake furnace
    struct HandlerFixture
    {
        using Message = etl::vector<uint8_t, MAX_MESSAGE_SIZE>;
        static constexpr uint32_t CLIENT = 100;

        struct Ack
        {
            uint32_t clientId;
            uint32_t requestId;
            bool success;
            std::string error;
        };

        MockLogBackend mockLogBackend{Log::LogLevel::None};
        std::unique_ptr<trompeloeil::expectation> allowLog = NAMED_ALLOW_CALL(mockLogBackend, WriteLog(_, _, _));
        Log::LogService logger{&mockLogBackend};
        ControlFixture control;
        MockTransport mockTransport;
        MockStateProvider mockStateProvider;
        MemoryFileStore files;
        Storage::FurnaceClock clock{files, logger};
        Storage::LastRunStore lastRuns{files, clock, logger};
        Storage::ProfileStore profiles{files, lastRuns};
        Settings::PreferencesStore preferences{files, logger};
        Storage::LogStore logs{files, logger};
        etl::circular_buffer<Storage::HistoryPoint, 10> historyBuffer;
        Storage::HistoryStore history{files, historyBuffer, std::chrono::seconds(10), logger};
        Storage::ElementStore elements{files, logger};
        FakeDebugInfo debugInfo;
        FurnaceMessageHandler handler;

        explicit HandlerFixture(ISimulatorControls* aSimulator = nullptr)
            : handler(control.mailbox, mockTransport, mockStateProvider, Stores{profiles, preferences, logs, history, elements, clock, debugInfo, lastRuns}, logger, aSimulator)
        {
            mockStateProvider.Reset();
            mockTransport.SetMessageHandler(&handler);
            files.files[{Folder::Profiles, "MyProfile.json"}] =
                R"({"unit":"C","segments":[{"target":500,"ramp_time":{"minutes":30},"dwell_time":{"hours":1}}]})";
        }

        void Post(const Message& aMessage, uint32_t aClient = CLIENT)
        {
            mockTransport.SimulateClientMessage(aClient, aMessage.data(), aMessage.size());
        }

        void Cycle()
        {
            control.Run(ControlFixture::CYCLE);
            handler.SendReplies();
        }

        [[nodiscard]] Ack GetAck(std::size_t anIndex) const
        {
            REQUIRE(anIndex < mockTransport.GetSentMessages().size());
            const auto& sent = mockTransport.GetSentMessages()[anIndex];
            const auto* envelope = ::Furnace::GetServerEnvelope(sent.data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::Ack);
            const auto* ack = envelope->message_as_Ack();
            return {sent.clientId, envelope->request_id(), ack->success(), ack->error() == nullptr ? "" : ack->error()->str()};
        }

        /// Send a message, run a control cycle, and return the only reply
        Ack Send(const Message& aMessage)
        {
            mockTransport.ClearSentMessages();
            Post(aMessage);
            Cycle();
            REQUIRE(mockTransport.GetSentMessages().size() == 1);
            return GetAck(0);
        }

        [[nodiscard]] State GetState() const
        {
            return control.Get().state;
        }
    };

    TEST_SUITE("FurnaceMessageHandler")
    {
        TEST_CASE("Load, start, stop and unload reach the control loop")
        {
            HandlerFixture fixture;

            CHECK(fixture.Send(TestClientEncoder::EncodeLoadCommand(1, "MyProfile")).success);
            CHECK(fixture.GetState() == State::ProfileReady);
            CHECK(fixture.control.Get().profileName == "MyProfile.json");

            CHECK(fixture.Send(TestClientEncoder::EncodeStartCommand(2)).success);
            REQUIRE(fixture.control.RunUntil(State::ProfileRunning, std::chrono::seconds(10)));

            CHECK(fixture.Send(TestClientEncoder::EncodeStopCommand(3)).success);
            CHECK(fixture.GetState() == State::ProfileStopped);

            CHECK(fixture.Send(TestClientEncoder::EncodeUnloadCommand(4)).success);
            CHECK(fixture.GetState() == State::ProfileEmpty);
        }

        TEST_CASE("A command isn't acknowledged until the control loop answers it")
        {
            HandlerFixture fixture;

            fixture.Post(TestClientEncoder::EncodeLoadCommand(7, "MyProfile"));
            fixture.handler.SendReplies();
            CHECK(fixture.mockTransport.GetSentMessages().empty());

            fixture.Cycle();
            const auto ack = fixture.GetAck(0);
            CHECK(ack.success);
            CHECK(ack.requestId == 7);
            CHECK(ack.clientId == HandlerFixture::CLIENT);
        }

        TEST_CASE("A refused command says what to do instead")
        {
            HandlerFixture fixture;
            const auto refuse = [&](const HandlerFixture::Message& aMessage)
            {
                const auto ack = fixture.Send(aMessage);
                CHECK_FALSE(ack.success);
                return ack.error;
            };
            const auto start = TestClientEncoder::EncodeStartCommand(5);
            const auto setMode = [&](::Furnace::FurnaceMode aMode) { CHECK(fixture.Send(TestClientEncoder::EncodeSetModeCommand(1, aMode)).success); };

            CHECK(refuse(start) == "Load a profile, or choose Profile first.");
            CHECK(refuse(TestClientEncoder::EncodeSetTempCommand(2, 100.0F)) == "Choose Manual first.");
            CHECK(refuse(TestClientEncoder::EncodeCalibrateCurrentCommand(2, 25.0F)) == "Start heating first, so there is current to measure.");
            setMode(::Furnace::FurnaceMode::Profile);
            CHECK(refuse(start) == "Load a profile first.");
            setMode(::Furnace::FurnaceMode::Manual);
            CHECK(refuse(TestClientEncoder::EncodeSetTempCommand(3, 1500.0F)) == "Enter a temperature between 20°C and 1200°C.");

            CHECK(fixture.Send(TestClientEncoder::EncodeSetTempCommand(4, 350.0F)).success);
            REQUIRE(fixture.control.RunUntil(State::ManualHolding, std::chrono::seconds(10)));
            CHECK(refuse(TestClientEncoder::EncodeLoadCommand(5, "MyProfile")) == "The furnace is heating. Press Stop first.");
            fixture.control.furnace.readings.isLidClosed = false;
            fixture.Cycle();
            CHECK(refuse(TestClientEncoder::EncodeLoadCommand(6, "MyProfile")) == "The furnace is paused because the lid is open. Press Stop first.");
        }

        TEST_CASE("Messages use the user's name for the equipment")
        {
            HandlerFixture fixture;
            Settings::Preferences preferences;
            Settings::Preferences::ErrorText error;
            REQUIRE(preferences.Set("Equipment_Type", "2", error));
            CHECK_FALSE(preferences.Set("Equipment_Type", "3", error));
            REQUIRE(fixture.preferences.Save(preferences));

            fixture.control.furnace.readings.isK2Closed = false;
            fixture.Cycle();
            CHECK(fixture.Send(TestClientEncoder::EncodeLoadCommand(1, "MyProfile")).success);
            CHECK(fixture.Send(TestClientEncoder::EncodeStartCommand(2)).error == "Press ON at the oven first.");
        }

        TEST_CASE("Each client gets the answer to its own command")
        {
            HandlerFixture fixture;

            fixture.Post(TestClientEncoder::EncodeStopCommand(11), 1);
            fixture.Post(TestClientEncoder::EncodeSetModeCommand(22, ::Furnace::FurnaceMode::Manual), 2);
            fixture.Post(TestClientEncoder::EncodeStartCommand(33), 3);
            fixture.Cycle();

            REQUIRE(fixture.mockTransport.GetSentMessages().size() == 3);
            CHECK(fixture.GetAck(1).clientId == 2);
            CHECK(fixture.GetAck(1).requestId == 22);
            CHECK(fixture.GetAck(1).success);
            CHECK(fixture.GetAck(2).clientId == 3);
            CHECK(fixture.GetAck(2).requestId == 33);
            CHECK_FALSE(fixture.GetAck(2).success);
        }

        TEST_CASE("Too many waiting commands are refused, and the space is reused")
        {
            HandlerFixture fixture;

            for (int round = 0; round < 3; ++round)
            {
                fixture.mockTransport.ClearSentMessages();
                for (uint32_t i = 0; i < Mailbox::MAX_COMMANDS; ++i)
                {
                    fixture.Post(TestClientEncoder::EncodeSetModeCommand(i, ::Furnace::FurnaceMode::Off));
                }
                CHECK(fixture.mockTransport.GetSentMessages().empty());

                fixture.Post(TestClientEncoder::EncodeSetModeCommand(99, ::Furnace::FurnaceMode::Off));
                CHECK(fixture.GetAck(0).requestId == 99);
                CHECK_FALSE(fixture.GetAck(0).success);

                fixture.Cycle();
                CHECK(fixture.mockTransport.GetSentMessages().size() == Mailbox::MAX_COMMANDS + 1);
            }
        }

        TEST_CASE("Loading an unknown profile fails")
        {
            HandlerFixture fixture;

            const auto ack = fixture.Send(TestClientEncoder::EncodeLoadCommand(4, "NonExistent"));
            CHECK_FALSE(ack.success);
            CHECK(ack.error.find("not found") != std::string::npos);
            CHECK(fixture.GetState() == State::Off);

            CHECK(fixture.Send(TestClientEncoder::EncodeSavePreferencesRequest(5, R"({"MAX_Temperature":60})")).success);
            const auto hot = fixture.Send(TestClientEncoder::EncodeLoadCommand(6, "MyProfile"));
            CHECK_FALSE(hot.success);
            CHECK_MESSAGE(hot.error.find("60") != std::string::npos, hot.error);
            CHECK(fixture.GetState() == State::Off);
        }

        TEST_CASE("Setting a temperature holds it in Manual mode")
        {
            HandlerFixture fixture;

            CHECK(fixture.Send(TestClientEncoder::EncodeSetModeCommand(1, ::Furnace::FurnaceMode::Manual)).success);
            CHECK(fixture.Send(TestClientEncoder::EncodeSetTempCommand(2, 350.5F)).success);
            REQUIRE(fixture.control.RunUntil(State::ManualHolding, std::chrono::seconds(10)));
            CHECK(fixture.control.Get().targetTemp == doctest::Approx(350.5F));
        }

        TEST_CASE("Every mode can be selected except Fault")
        {
            HandlerFixture fixture;

            CHECK(fixture.Send(TestClientEncoder::EncodeSetModeCommand(1, ::Furnace::FurnaceMode::Profile)).success);
            CHECK(fixture.GetState() == State::ProfileEmpty);
            CHECK(fixture.Send(TestClientEncoder::EncodeSetModeCommand(2, ::Furnace::FurnaceMode::Manual)).success);
            CHECK(fixture.GetState() == State::ManualIdle);
            CHECK(fixture.Send(TestClientEncoder::EncodeSetModeCommand(3, ::Furnace::FurnaceMode::Off)).success);
            CHECK(fixture.GetState() == State::Off);
            CHECK_FALSE(fixture.Send(TestClientEncoder::EncodeSetModeCommand(4, ::Furnace::FurnaceMode::Fault)).success);
            CHECK(fixture.GetState() == State::Off);
        }

        TEST_CASE("A place past the end of the profile is refused, not wrapped")
        {
            HandlerFixture fixture;
            CHECK(fixture.Send(TestClientEncoder::EncodeLoadCommand(1, "MyProfile")).success);

            CHECK_FALSE(fixture.Send(TestClientEncoder::EncodeJumpCommand(2, 10000000U)).success);
            CHECK_FALSE(fixture.Send(TestClientEncoder::EncodeJumpCommand(3, 4294967295U)).success);
            CHECK(fixture.Send(TestClientEncoder::EncodeJumpCommand(4, 0U)).success);
            CHECK(fixture.GetState() == State::ProfileReady);
        }

        TEST_CASE("Clear Fault is refused until the cause is gone")
        {
            HandlerFixture fixture;
            fixture.control.furnace.readings.caseTemp = 90.0F;
            fixture.Cycle();
            REQUIRE(fixture.GetState() == State::Fault);

            CHECK(fixture.Send(TestClientEncoder::EncodeStartCommand(1)).error == "Fix the fault, then press Clear Fault.");
            CHECK(fixture.Send(TestClientEncoder::EncodeClearFaultCommand(1)).error ==
                  "Error 103: Case over maximum temperature. Press Clear Fault once it's fixed.");

            // What is wrong now, not what tripped it
            fixture.control.furnace.readings.caseTemp = 30.0F;
            fixture.control.furnace.readings.isCaseValid = false;
            fixture.control.furnace.readings.caseError = Control::SensorError::OpenCircuit;
            CHECK(fixture.Send(TestClientEncoder::EncodeClearFaultCommand(1)).error ==
                  "Error 202: Case thermocouple fault: open circuit. Press Clear Fault once it's fixed.");
            CHECK(fixture.GetState() == State::Fault);

            fixture.control.furnace.readings.isCaseValid = true;
            CHECK(fixture.Send(TestClientEncoder::EncodeClearFaultCommand(2)).success);
            CHECK(fixture.GetState() == State::Off);
        }

        TEST_CASE("A clamp meter reading calibrates the current while heating")
        {
            HandlerFixture fixture;
            CHECK_FALSE(fixture.Send(TestClientEncoder::EncodeCalibrateCurrentCommand(1, 25.0F)).success);
            fixture.control.furnace.readings.kilnTemp = 300.0F;
            CHECK(fixture.Send(TestClientEncoder::EncodeSetModeCommand(2, ::Furnace::FurnaceMode::Manual)).success);
            CHECK(fixture.Send(TestClientEncoder::EncodeSetTempCommand(3, 900.0F)).success);
            fixture.control.Run(std::chrono::seconds(12));
            CHECK(fixture.Send(TestClientEncoder::EncodeCalibrateCurrentCommand(4, 25.0F)).success);
            CHECK(fixture.control.Get().calibration.factor == doctest::Approx(1.25F));
        }

        TEST_CASE("Simulator commands only work in the simulator")
        {
            HandlerFixture furnace;
            CHECK_FALSE(furnace.Send(TestClientEncoder::EncodeSetTimeScaleCommand(1, 10.0F)).success);
            CHECK_FALSE(furnace.Send(TestClientEncoder::EncodePressButtonCommand(2, ::Furnace::FurnaceButton::On)).success);

            CHECK_FALSE(furnace.Send(TestClientEncoder::EncodeSetSimulatedFaultCommand(3, ::Furnace::SimulatedFault::SsrStuckOn, true)).success);

            CHECK_FALSE(furnace.Send(TestClientEncoder::EncodeSetLidCommand(4, true)).success);
            CHECK_FALSE(furnace.Send(TestClientEncoder::EncodeSetInternetCommand(4, true)).success);
            CHECK_FALSE(furnace.Send(TestClientEncoder::EncodeSetSimulatedConditionCommand(4, ::Furnace::SimulatedCondition::LineVoltage, 90.0F)).success);

            FakeSimulatorControls controls;
            HandlerFixture simulator(&controls);
            CHECK(simulator.Send(TestClientEncoder::EncodeSetSimulatedFaultCommand(3, ::Furnace::SimulatedFault::SsrStuckOn, true)).success);
            CHECK(controls.fault == ::Furnace::SimulatedFault::SsrStuckOn);
            CHECK(simulator.Send(TestClientEncoder::EncodeSetTimeScaleCommand(1, 10.0F)).success);
            CHECK(simulator.Send(TestClientEncoder::EncodePressButtonCommand(2, ::Furnace::FurnaceButton::Off)).success);
            CHECK(controls.timeScale == doctest::Approx(10.0F));
            CHECK(controls.button == false);
            CHECK(simulator.Send(TestClientEncoder::EncodeSetInternetCommand(4, true)).success);
            CHECK(controls.hasInternet);
            CHECK(simulator.Send(TestClientEncoder::EncodeSetSimulatedConditionCommand(4, ::Furnace::SimulatedCondition::LineVoltage, 90.0F)).success);
            CHECK(controls.condition == std::pair(::Furnace::SimulatedCondition::LineVoltage, 90.0F));
            CHECK(simulator.Send(TestClientEncoder::EncodeSetLidCommand(4, true)).success);
            CHECK(controls.isLidOpen);
            CHECK(simulator.Send(TestClientEncoder::EncodeSetLidCommand(5, false)).success);
            CHECK_FALSE(controls.isLidOpen);
        }

        TEST_CASE("Invalid message sends error response")
        {
            HandlerFixture fixture;

            // Send garbage data
            uint8_t garbage[] = {0x01, 0x02, 0x03, 0x04, 0x05};
            fixture.mockTransport.SimulateClientMessage(100, garbage, sizeof(garbage));

            // Verify Error response
            auto* sent = fixture.mockTransport.GetLastSentMessage();
            REQUIRE(sent != nullptr);
            auto* envelope = ::Furnace::GetServerEnvelope(sent->data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::Error);
            auto* error = envelope->message_as_Error();
            REQUIRE(error->code() == ErrorCode::BadRequest);
        }

        TEST_CASE("A message with nothing in it is answered, and refused if something was needed")
        {
            using Type = ::Furnace::ClientMessage;
            const std::set<Type> complete = {Type::StopCommand, Type::HistoryRequest, Type::ListProfilesRequest, Type::GetPreferencesRequest,
                                             Type::GetDebugInfoRequest, Type::ListLogsRequest, Type::DismissDriftCommand, Type::SetClockCommand, Type::GetBackupRequest};
            const std::set<Type> refusedByState = {Type::StartCommand, Type::UnloadCommand, Type::ClearFaultCommand, Type::LearnCurrentCommand};
            FakeSimulatorControls controls;
            for (const Type type : ::Furnace::EnumValuesClientMessage())
            {
                if (type != Type::NONE)
                {
                    const std::string name = ::Furnace::EnumNameClientMessage(type);
                    CAPTURE(name);
                    HandlerFixture fixture(&controls);
                    fixture.Cycle();
                    flatbuffers::FlatBufferBuilder builder(64);
                    fixture.Post(TestClientEncoder::Finish(builder, 5U, type, 0));
                    fixture.Cycle();
                    REQUIRE(fixture.mockTransport.GetSentMessages().size() == 1);
                    const auto* envelope = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetSentMessages()[0].data.data());
                    CHECK(envelope->request_id() == 5U);
                    const auto* ack = envelope->message_as_Ack();
                    const bool isRefused = (envelope->message_type() == ::Furnace::ServerMessage::Error) || ((ack != nullptr) && (!ack->success()));
                    if (refusedByState.count(type) == 0U)
                    {
                        CHECK(isRefused == (complete.count(type) == 0U));
                    }
                }
            }
        }

        TEST_CASE("A request that leaves out a part it needs, or isn't known, is refused")
        {
            using Type = ::Furnace::ClientMessage;
            for (const Type type : {Type::LoadCommand, Type::GetProfileRequest, Type::SaveProfileRequest, Type::DeleteProfileRequest,
                                    Type::SavePreferencesRequest, Type::RestoreBackupRequest, Type::GetLogRequest, static_cast<Type>(200)})
            {
                CAPTURE(static_cast<int>(type));
                HandlerFixture fixture;
                flatbuffers::FlatBufferBuilder builder(64);
                const auto empty = flatbuffers::Offset<void>(builder.EndTable(builder.StartTable()));
                fixture.Post(TestClientEncoder::Finish(builder, 5U, type, empty));
                REQUIRE(fixture.mockTransport.GetSentMessages().size() == 1);
                const auto* error = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetSentMessages()[0].data.data())->message_as_Error();
                REQUIRE(error != nullptr);
                CHECK(error->code() == ErrorCode::BadRequest);
                CHECK(error->message()->str() == ((type == static_cast<Type>(200)) ? "Unknown message type" : "Invalid message format"));
            }
        }

        TEST_CASE("Only one set of control preferences can wait at a time")
        {
            HandlerFixture fixture;
            Backup backup;
            fixture.Post(TestClientEncoder::EncodeSavePreferencesRequest(1, R"({"PID_Kp":7})"));
            CHECK(fixture.mockTransport.GetSentMessages().empty());
            fixture.Post(TestClientEncoder::EncodeSavePreferencesRequest(2, R"({"PID_Kp":8})"));
            CHECK(fixture.GetAck(0).error == "Other preferences are being saved; try again");
            fixture.Post(TestClientEncoder::EncodeRestoreBackupRequest(3, backup));
            CHECK(fixture.GetAck(1).error == "Other preferences are being saved; try again");
            fixture.Cycle();
            CHECK(fixture.GetAck(2).requestId == 1);
            CHECK(fixture.GetAck(2).success);
            CHECK(fixture.preferences.Get().GetNumber("PID_Kp") == 7.0F);
            CHECK(fixture.Send(TestClientEncoder::EncodeSavePreferencesRequest(4, R"({"PID_Kp":8})")).success);
            CHECK(fixture.preferences.Get().GetNumber("PID_Kp") == 8.0F);
        }

        TEST_CASE("Preferences that were refused don't come back with a backup, and a backup that was only checked isn't used")
        {
            HandlerFixture fixture;
            fixture.Cycle();
            fixture.Post(TestClientEncoder::EncodeGetBackupRequest(1));
            const auto* response = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetLastSentMessage()->data.data())->message_as_BackupResponse();
            REQUIRE(response != nullptr);
            Backup backup{"{}", "", response->elements()->str(), response->last_runs()->str(), false};
            Control::Calibration calibration{0.0F, 1.5F, 20.0F, true};
            etl::string<256> text;
            Storage::WriteCalibration(calibration, text);
            backup.calibration = text.c_str();

            // The first is valid, and the second isn't
            CHECK_FALSE(fixture.Send(TestClientEncoder::EncodeSavePreferencesRequest(2, R"({"PID_Kp":7,"PID_Ki":"x"})")).success);
            backup.check_only = true;
            CHECK(fixture.Send(TestClientEncoder::EncodeRestoreBackupRequest(3, backup)).success);
            CHECK(fixture.Send(TestClientEncoder::EncodeSavePreferencesRequest(4, R"({"PID_Kd":3})")).success);
            CHECK_FALSE(fixture.control.Get().calibration.isCalibrated);

            CHECK_FALSE(fixture.Send(TestClientEncoder::EncodeSavePreferencesRequest(5, R"({"PID_Kp":7,"PID_Ki":"x"})")).success);
            backup.check_only = false;
            CHECK(fixture.Send(TestClientEncoder::EncodeRestoreBackupRequest(6, backup)).success);
            CHECK(fixture.control.Get().calibration.factor == doctest::Approx(1.5F));
            CHECK(fixture.preferences.Get().GetNumber("PID_Kp") == 20.0F);
            CHECK(fixture.preferences.Get().GetNumber("PID_Kd") == 3.0F);
        }

        TEST_CASE("A refused place or calibration says why")
        {
            HandlerFixture fixture;
            fixture.control.furnace.readings.kilnTemp = 300.0F;
            CHECK(fixture.Send(TestClientEncoder::EncodeLoadCommand(1, "MyProfile")).success);
            CHECK(fixture.Send(TestClientEncoder::EncodeJumpCommand(2, 10000000U)).error == "That is past the end of the profile.");
            CHECK(fixture.Send(TestClientEncoder::EncodeSetModeCommand(2, ::Furnace::FurnaceMode::Manual)).success);
            CHECK(fixture.Send(TestClientEncoder::EncodeLearnCurrentCommand(3)).error == "Calibrate the current sensor first.");
            CHECK(fixture.Send(TestClientEncoder::EncodeSetTempCommand(3, 900.0F)).success);
            REQUIRE(fixture.control.RunUntil(State::ManualHolding, std::chrono::seconds(10)));
            CHECK(fixture.Send(TestClientEncoder::EncodeCalibrateCurrentCommand(4, 25.0F)).error == "Not enough heating measured yet. Try again in a few seconds.");
            fixture.control.Run(std::chrono::seconds(12));
            CHECK(fixture.Send(TestClientEncoder::EncodeCalibrateCurrentCommand(5, 150.0F)).error == "Too far from the sensor's reading. Check the meter and the sensor.");
        }

        TEST_CASE("A log can be read up to its very end, and not past it")
        {
            HandlerFixture fixture;
            fixture.files.files[{Folder::Logs, "00001_a.csv"}] = "1234";
            fixture.Post(TestClientEncoder::EncodeGetLogRequest(1, "00001_a.csv", 4U));
            const auto* envelope = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetLastSentMessage()->data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::LogContentResponse);
            fixture.Post(TestClientEncoder::EncodeGetLogRequest(2, "00001_a.csv", 5U));
            envelope = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetLastSentMessage()->data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::Error);
            CHECK(envelope->message_as_Error()->code() == ErrorCode::NotFound);
            CHECK(envelope->message_as_Error()->message()->str() == "Log not found");
        }

        TEST_CASE("History comes with every startup, so that its times can be dated")
        {
            HandlerFixture fixture;
            fixture.clock.Load(0U);
            fixture.clock.SetTime(1798381800000, Storage::TimeSource::Internet);
            fixture.clock.Load(5000U);
            fixture.Post(TestClientEncoder::EncodeHistoryRequest(1, 0U, 0));
            const auto* history = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetLastSentMessage()->data.data())->message_as_HistoryResponse();
            REQUIRE(history != nullptr);
            REQUIRE(history->startups()->size() == 2U);
            CHECK(history->startups()->Get(0)->start_s() == 600U);
            CHECK(history->startups()->Get(0)->zero_ms() == 1798381800000 - 600000);
            CHECK(history->startups()->Get(1)->start_s() == 5600U);
            CHECK(history->startups()->Get(1)->zero_ms() == 0);
        }

        TEST_CASE("A full list of profiles with the longest names and descriptions fits in one message")
        {
            HandlerFixture fixture;
            fixture.files.files.clear();
            for (std::size_t i = 0; i < Storage::MAX_PROFILES; ++i)
            {
                const std::string name = std::to_string(100 + i) + std::string(Furnace::MAX_PROFILE_NAME_LEN - 8, 'n') + ".json";
                fixture.files.files[{Folder::Profiles, name}] = R"({"description":")" + std::string(500, 'd') + "\"}";
            }

            fixture.Post(TestClientEncoder::EncodeListProfilesRequest(10));

            const auto* envelope = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetLastSentMessage()->data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::ProfileListResponse);
            CHECK(envelope->request_id() == 10);
            const auto* list = envelope->message_as_ProfileListResponse()->profiles();
            REQUIRE(list->size() == Storage::MAX_PROFILES);
            CHECK(list->Get(31)->name()->size() == Furnace::MAX_PROFILE_NAME_LEN);
            CHECK(list->Get(31)->description()->size() == Storage::MAX_LISTED_DESCRIPTION);
            CHECK(list->Get(31)->size() == 518U);
        }

        TEST_CASE("The largest profile can be read, and a missing one is an error")
        {
            HandlerFixture fixture;
            fixture.files.files[{Folder::Profiles, "stored.json"}] = std::string(Storage::MAX_PROFILE_SIZE, 'x');

            fixture.Post(TestClientEncoder::EncodeGetProfileRequest(12, "stored.json"));
            const auto* envelope = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetLastSentMessage()->data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::ProfileContentResponse);
            CHECK(envelope->message_as_ProfileContentResponse()->name()->str() == "stored.json");
            CHECK(envelope->message_as_ProfileContentResponse()->content()->size() == Storage::MAX_PROFILE_SIZE);

            fixture.Post(TestClientEncoder::EncodeGetProfileRequest(13, "missing.json"));
            envelope = ::Furnace::GetServerEnvelope(fixture.mockTransport.GetLastSentMessage()->data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::Error);
            CHECK(envelope->message_as_Error()->code() == ErrorCode::NotFound);
        }

        TEST_CASE("BroadcastState sends state to all clients")
        {
            HandlerFixture fixture;

            fixture.mockStateProvider.State().mode = ::Furnace::FurnaceMode::Profile;
            fixture.mockStateProvider.State().kilnTemp = 500.0f;

            fixture.handler.BroadcastState();

            auto& messages = fixture.mockTransport.GetSentMessages();
            REQUIRE(messages.size() == 1);
            REQUIRE(messages[0].isBroadcast == true);

            auto* envelope = ::Furnace::GetServerEnvelope(messages[0].data.data());
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::State);
            auto* state = envelope->message_as_State();
            REQUIRE(state->mode() == ::Furnace::FurnaceMode::Profile);
            REQUIRE(state->kiln_temp() == doctest::Approx(500.0f));
        }
    }
} // namespace HeatTreatFurnace::Test
