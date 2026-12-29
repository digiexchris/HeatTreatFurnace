#include <doctest/doctest.h>
#include "Communication/MessageCodec.hpp"
#include "Communication/Generated/furnace_generated.h"
#include "TestClientEncoder.hpp"
#include <cstring>
#include <iterator>

namespace HeatTreatFurnace::Test
{
    using namespace HeatTreatFurnace::Communication;

    TEST_SUITE("MessageCodec")
    {
        TEST_CASE("DecodeClientEnvelope - valid JumpCommand")
        {
            auto msg = TestClientEncoder::EncodeJumpCommand(123, 725);

            auto decoded = MessageCodec::DecodeClientEnvelope(msg.data(), msg.size());

            REQUIRE(decoded.isValid);
            REQUIRE(decoded.requestId == 123);
            REQUIRE(decoded.messageType == ::Furnace::ClientMessage::JumpCommand);
            REQUIRE(decoded.envelope != nullptr);

            auto* cmd = decoded.envelope->message_as_JumpCommand();
            REQUIRE(cmd != nullptr);
            REQUIRE(cmd->seconds() == 725);
        }

        TEST_CASE("DecodeClientEnvelope - valid LoadCommand")
        {
            auto msg = TestClientEncoder::EncodeLoadCommand(456, "test_profile");

            auto decoded = MessageCodec::DecodeClientEnvelope(msg.data(), msg.size());

            REQUIRE(decoded.isValid);
            REQUIRE(decoded.requestId == 456);
            REQUIRE(decoded.messageType == ::Furnace::ClientMessage::LoadCommand);

            auto* cmd = decoded.envelope->message_as_LoadCommand();
            REQUIRE(cmd != nullptr);
            REQUIRE(cmd->profile() != nullptr);
            REQUIRE(std::strcmp(cmd->profile()->c_str(), "test_profile") == 0);
        }

        TEST_CASE("DecodeClientEnvelope - valid SetTempCommand")
        {
            auto msg = TestClientEncoder::EncodeSetTempCommand(789, 500.5f);

            auto decoded = MessageCodec::DecodeClientEnvelope(msg.data(), msg.size());

            REQUIRE(decoded.isValid);
            REQUIRE(decoded.requestId == 789);
            REQUIRE(decoded.messageType == ::Furnace::ClientMessage::SetTempCommand);

            auto* cmd = decoded.envelope->message_as_SetTempCommand();
            REQUIRE(cmd != nullptr);
            REQUIRE(cmd->temperature() == doctest::Approx(500.5f));
        }

        TEST_CASE("DecodeClientEnvelope - valid SetModeCommand")
        {
            auto msg = TestClientEncoder::EncodeSetModeCommand(100, ::Furnace::FurnaceMode::Profile);

            auto decoded = MessageCodec::DecodeClientEnvelope(msg.data(), msg.size());

            REQUIRE(decoded.isValid);
            REQUIRE(decoded.requestId == 100);
            REQUIRE(decoded.messageType == ::Furnace::ClientMessage::SetModeCommand);

            auto* cmd = decoded.envelope->message_as_SetModeCommand();
            REQUIRE(cmd != nullptr);
            REQUIRE(cmd->mode() == ::Furnace::FurnaceMode::Profile);
        }

        TEST_CASE("DecodeClientEnvelope - null data returns invalid")
        {
            auto decoded = MessageCodec::DecodeClientEnvelope(nullptr, 0);

            REQUIRE_FALSE(decoded.isValid);
            REQUIRE(decoded.envelope == nullptr);
        }

        TEST_CASE("DecodeClientEnvelope - empty data returns invalid")
        {
            uint8_t data[1] = {0};

            auto decoded = MessageCodec::DecodeClientEnvelope(data, 0);

            REQUIRE_FALSE(decoded.isValid);
        }

        TEST_CASE("DecodeClientEnvelope - malformed data returns invalid")
        {
            uint8_t garbage[] = {0x01, 0x02, 0x03, 0x04, 0x05};

            auto decoded = MessageCodec::DecodeClientEnvelope(garbage, sizeof(garbage));

            REQUIRE_FALSE(decoded.isValid);
        }

        TEST_CASE("EncodeAck - success without error")
        {
            etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;

            auto size = MessageCodec::EncodeAck(123, true, nullptr, buffer);

            REQUIRE(size > 0);
            REQUIRE(buffer.size() == size);

            // Verify the encoded message
            flatbuffers::Verifier verifier(buffer.data(), buffer.size());
            REQUIRE(verifier.VerifyBuffer<::Furnace::ServerEnvelope>());

            auto* envelope = ::Furnace::GetServerEnvelope(buffer.data());
            REQUIRE(envelope != nullptr);
            REQUIRE(envelope->request_id() == 123);
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::Ack);

            auto* ack = envelope->message_as_Ack();
            REQUIRE(ack != nullptr);
            REQUIRE(ack->success() == true);
            REQUIRE(ack->error() == nullptr);
        }

        TEST_CASE("EncodeAck - failure with error message")
        {
            etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;

            auto size = MessageCodec::EncodeAck(456, false, "Something failed", buffer);

            REQUIRE(size > 0);

            auto* envelope = ::Furnace::GetServerEnvelope(buffer.data());
            REQUIRE(envelope != nullptr);
            REQUIRE(envelope->request_id() == 456);

            auto* ack = envelope->message_as_Ack();
            REQUIRE(ack != nullptr);
            REQUIRE(ack->success() == false);
            REQUIRE(ack->error() != nullptr);
            REQUIRE(std::strcmp(ack->error()->c_str(), "Something failed") == 0);
        }

        TEST_CASE("EncodeError - with code and message")
        {
            etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;

            auto size = MessageCodec::EncodeError(789, 404, "Not found", buffer);

            REQUIRE(size > 0);

            auto* envelope = ::Furnace::GetServerEnvelope(buffer.data());
            REQUIRE(envelope != nullptr);
            REQUIRE(envelope->request_id() == 789);
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::Error);

            auto* error = envelope->message_as_Error();
            REQUIRE(error != nullptr);
            REQUIRE(error->code() == 404);
            REQUIRE(std::strcmp(error->message()->c_str(), "Not found") == 0);
        }

        TEST_CASE("EncodeState - every field arrives in its own place")
        {
            FurnaceStateData state;
            state.mode = ::Furnace::FurnaceMode::Manual;
            state.profileState = ::Furnace::ProfileSubState::Stopped;
            state.manualState = ::Furnace::ManualSubState::Checking;
            state.equipment = ::Furnace::Equipment::Oven;
            state.timeSource = ::Furnace::TimeSource::Browser;
            state.profileName = "TestProfile";
            state.step = "Ramp to 800";
            state.errorMessage = "Too hot";
            state.simulatedConditions = {1.5F, 2.5F};
            state.kilnTemp = 1.5F;
            state.setTemp = 2.5F;
            state.boardTemp = 3.5F;
            state.caseTemp = 4.5F;
            state.tempChange = 5.5F;
            state.timeScale = 6.5F;
            state.elementCurrent = 7.5F;
            state.energy = 8.5F;
            state.powerKw = 9.5F;
            state.restoredKilnTemp = 10.5F;
            state.ageingPercent = 11.5F;
            state.ssrOnCurrent = 12.5F;
            state.progStartMs = 13;
            state.progEndMs = 14;
            state.currTimeMs = 15;
            state.clockMs = 16;
            state.startTimeMs = 17;
            state.allowedCommands = 18U;
            state.simulatedFaults = 19U;
            state.runSeconds = 20U;
            state.runWaitingSeconds = 21U;
            state.holdSeconds = 22U;
            state.placeSeconds = 23U;
            state.stoppedPlaceSeconds = 24U;
            state.profileLengthSeconds = 25U;
            state.pauseLeftSeconds = 26U;
            state.ssrReportNumber = 27U;
            state.ssrReportMs = 28U;
            state.ssrOnMs = 29U;
            state.faultCode = 30U;
            state.lastFaultCode = 31U;
            state.driftPercent = 32;
            state.heatPercent = 33U;
            state.selfTestStep = 34U;
            state.placeSegment = 35U;

            etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;
            REQUIRE(MessageCodec::EncodeState(77, state, buffer) > 0);
            const auto* envelope = ::Furnace::GetServerEnvelope(buffer.data());
            CHECK(envelope->request_id() == 77);
            const auto* sent = envelope->message_as_State();
            REQUIRE(sent != nullptr);

            CHECK(sent->mode() == ::Furnace::FurnaceMode::Manual);
            CHECK(sent->profile_state() == ::Furnace::ProfileSubState::Stopped);
            CHECK(sent->manual_state() == ::Furnace::ManualSubState::Checking);
            CHECK(sent->equipment() == ::Furnace::Equipment::Oven);
            CHECK(sent->time_source() == ::Furnace::TimeSource::Browser);
            CHECK(sent->profile_name()->str() == "TestProfile");
            CHECK(sent->step()->str() == "Ramp to 800");
            CHECK(sent->error_message()->str() == "Too hot");
            REQUIRE(sent->simulated_conditions()->size() == 2U);
            CHECK(sent->simulated_conditions()->Get(1) == 2.5F);
            CHECK(sent->last_run() == nullptr);
            CHECK(sent->kiln_temp() == 1.5F);
            CHECK(sent->set_temp() == 2.5F);
            CHECK(sent->board_temp() == 3.5F);
            CHECK(sent->case_temp() == 4.5F);
            CHECK(sent->temp_change() == 5.5F);
            CHECK(sent->time_scale() == 6.5F);
            CHECK(sent->element_current() == 7.5F);
            CHECK(sent->energy_kwh() == 8.5F);
            CHECK(sent->power_kw() == 9.5F);
            CHECK(sent->restored_kiln_temp() == 10.5F);
            CHECK(sent->ageing_percent() == 11.5F);
            CHECK(sent->ssr_on_current() == 12.5F);
            CHECK(sent->prog_start_ms() == 13);
            CHECK(sent->prog_end_ms() == 14);
            CHECK(sent->curr_time_ms() == 15);
            CHECK(sent->clock_ms() == 16);
            CHECK(sent->start_ms() == 17);
            CHECK(sent->allowed_commands() == 18U);
            CHECK(sent->simulated_faults() == 19U);
            CHECK(sent->run_time_s() == 20U);
            CHECK(sent->run_waiting_s() == 21U);
            CHECK(sent->hold_time_s() == 22U);
            CHECK(sent->place_s() == 23U);
            CHECK(sent->stopped_place_s() == 24U);
            CHECK(sent->profile_length_s() == 25U);
            CHECK(sent->pause_left_s() == 26U);
            CHECK(sent->ssr_report_number() == 27U);
            CHECK(sent->ssr_report_ms() == 28U);
            CHECK(sent->ssr_on_ms() == 29U);
            CHECK(sent->fault_code() == 30U);
            CHECK(sent->last_fault_code() == 31U);
            CHECK(sent->drift_percent() == 32);
            CHECK(sent->heat_percent() == 33U);
            CHECK(sent->self_test_step() == 34U);
            CHECK(sent->place_segment() == 35U);
        }

        TEST_CASE("EncodeState - every flag arrives in its own place")
        {
            struct Flag
            {
                bool FurnaceStateData::* field;
                bool (::Furnace::State::*sent)() const;
            };
            const Flag flags[] = {
                {&FurnaceStateData::isSimulator, &::Furnace::State::is_simulator},
                {&FurnaceStateData::hasSimulatedInternet, &::Furnace::State::simulated_internet},
                {&FurnaceStateData::isWaitingForTemperature, &::Furnace::State::waiting_for_temperature},
                {&FurnaceStateData::isK1Closed, &::Furnace::State::heater_contactor_closed},
                {&FurnaceStateData::isK2Closed, &::Furnace::State::main_contactor_closed},
                {&FurnaceStateData::isCurrentCalibrated, &::Furnace::State::current_calibrated},
                {&FurnaceStateData::isRestored, &::Furnace::State::is_restored},
                {&FurnaceStateData::hasStoppedPlace, &::Furnace::State::has_stopped_place},
                {&FurnaceStateData::isRunEnded, &::Furnace::State::run_ended},
                {&FurnaceStateData::isVoltageKnown, &::Furnace::State::voltage_known},
                {&FurnaceStateData::isLearningCurrent, &::Furnace::State::learning_current},
                {&FurnaceStateData::isLidSwitchFitted, &::Furnace::State::lid_switch_fitted},
                {&FurnaceStateData::isLidOpen, &::Furnace::State::lid_open},
                {&FurnaceStateData::hasLidTimedOut, &::Furnace::State::lid_timed_out},
            };
            for (std::size_t i = 0; i < std::size(flags); ++i)
            {
                CAPTURE(i);
                FurnaceStateData state;
                state.*flags[i].field = true;
                etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;
                REQUIRE(MessageCodec::EncodeState(0, state, buffer) > 0);
                const auto* sent = ::Furnace::GetServerEnvelope(buffer.data())->message_as_State();
                for (std::size_t other = 0; other < std::size(flags); ++other)
                {
                    CAPTURE(other);
                    CHECK((sent->*flags[other].sent)() == (other == i));
                }
            }
        }

        TEST_CASE("EncodeState - the last run arrives, with whether its energy is known")
        {
            for (const bool hasEnergy : {true, false})
            {
                FurnaceStateData state;
                state.lastRun = LastRunData{};
                state.lastRun->timeSeconds = 1234U;
                state.lastRun->energy = 5.5F;
                state.lastRun->hasEnergy = hasEnergy;
                state.lastRun->endTimeMs = 1798381800000;
                state.lastRun->isEdited = !hasEnergy;
                etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;
                REQUIRE(MessageCodec::EncodeState(0, state, buffer) > 0);
                const auto* run = ::Furnace::GetServerEnvelope(buffer.data())->message_as_State()->last_run();
                REQUIRE(run != nullptr);
                CHECK(run->time_s() == 1234U);
                CHECK(run->energy_kwh() == 5.5F);
                CHECK(run->has_energy() == hasEnergy);
                CHECK(run->end_ms() == 1798381800000);
                CHECK(run->edited() == !hasEnergy);
            }
        }

        TEST_CASE("EncodeProfileListResponse - empty list")
        {
            etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;

            auto size = MessageCodec::EncodeProfileListResponse(100, {}, 0.0F, buffer);

            REQUIRE(size > 0);

            auto* envelope = ::Furnace::GetServerEnvelope(buffer.data());
            REQUIRE(envelope != nullptr);
            REQUIRE(envelope->request_id() == 100);
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::ProfileListResponse);

            auto* resp = envelope->message_as_ProfileListResponse();
            REQUIRE(resp != nullptr);
            REQUIRE(resp->profiles() != nullptr);
            REQUIRE(resp->profiles()->size() == 0);
        }

        TEST_CASE("EncodePreferencesResponse - with JSON")
        {
            etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;

            auto size = MessageCodec::EncodePreferencesResponse(200, R"({"key": "value"})", buffer);

            REQUIRE(size > 0);

            auto* envelope = ::Furnace::GetServerEnvelope(buffer.data());
            REQUIRE(envelope != nullptr);
            REQUIRE(envelope->request_id() == 200);
            REQUIRE(envelope->message_type() == ::Furnace::ServerMessage::PreferencesResponse);

            auto* resp = envelope->message_as_PreferencesResponse();
            REQUIRE(resp != nullptr);
            REQUIRE(std::strcmp(resp->json()->c_str(), R"({"key": "value"})") == 0);
        }
    }
} // namespace HeatTreatFurnace::Test
