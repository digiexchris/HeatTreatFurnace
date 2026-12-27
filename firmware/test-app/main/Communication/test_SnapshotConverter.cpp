#include <doctest/doctest.h>
#include <string>
#include "Communication/MessageCodec.hpp"
#include "Communication/SnapshotConverter.hpp"
#include "Communication/Generated/furnace_generated.h"

namespace HeatTreatFurnace::Test
{
    using namespace HeatTreatFurnace::Communication;
    using Mode = ::Furnace::FurnaceMode;
    using ProfileState = ::Furnace::ProfileSubState;
    using ManualState = ::Furnace::ManualSubState;

    TEST_SUITE("SnapshotConverter")
    {
        TEST_CASE("Every control state has its own combination of mode and sub-state")
        {
            struct Row
            {
                Control::State state;
                Mode mode;
                ProfileState profile;
                ManualState manual;
            };
            const Row rows[] = {
                {Control::State::Off, Mode::Off, ProfileState::None, ManualState::Off},
                {Control::State::ProfileEmpty, Mode::Profile, ProfileState::None, ManualState::Off},
                {Control::State::ProfileReady, Mode::Profile, ProfileState::Loaded, ManualState::Off},
                {Control::State::ProfileChecking, Mode::Profile, ProfileState::Checking, ManualState::Off},
                {Control::State::ProfileRunning, Mode::Profile, ProfileState::Running, ManualState::Off},
                {Control::State::ProfileStopped, Mode::Profile, ProfileState::Stopped, ManualState::Off},
                {Control::State::ProfileCompleted, Mode::Profile, ProfileState::Completed, ManualState::Off},
                {Control::State::ManualIdle, Mode::Manual, ProfileState::None, ManualState::Off},
                {Control::State::ManualChecking, Mode::Manual, ProfileState::None, ManualState::Checking},
                {Control::State::ManualHolding, Mode::Manual, ProfileState::None, ManualState::On},
                {Control::State::Fault, Mode::Fault, ProfileState::None, ManualState::Off},
            };

            for (const Row& row : rows)
            {
                CAPTURE(static_cast<int>(row.state));
                Control::Snapshot snapshot;
                snapshot.state = row.state;
                FurnaceStateData state;
                FillState(snapshot, 0, state);
                CHECK(state.mode == row.mode);
                CHECK(state.profileState == row.profile);
                CHECK(state.manualState == row.manual);
            }
        }

        TEST_CASE("Progress, readings and allowed commands reach the client")
        {
            Control::Snapshot snapshot;
            snapshot.state = Control::State::ProfileRunning;
            snapshot.readings.kilnTemp = 512.5F;
            snapshot.readings.caseTemp = 33.0F;
            snapshot.elementCurrent = 29.5F;
            snapshot.ssrReport = {7U, Control::Micros{1000020}, Control::Micros{400000}, 30.0F};
            snapshot.readings.isK1Closed = true;
            snapshot.readings.isK2Closed = true;
            snapshot.targetTemp = 520.0F;
            snapshot.hasTarget = true;
            snapshot.power = 49.6F;
            snapshot.allowed = 0x30U;
            snapshot.isWaitingForTemperature = true;
            snapshot.profileName = "anneal.json";
            snapshot.segment = 2U;
            snapshot.segmentCount = 3U;
            snapshot.profileElapsed = Control::Millis{60000};
            snapshot.profileLength = Control::Millis{200000};

            FurnaceStateData data;
            FillState(snapshot, 1000000, data);
            etl::vector<uint8_t, MAX_MESSAGE_SIZE> buffer;
            REQUIRE(MessageCodec::EncodeState(0, data, buffer) > 0);
            const auto* state = ::Furnace::GetServerEnvelope(buffer.data())->message_as_State();

            CHECK(state->kiln_temp() == doctest::Approx(512.5F));
            CHECK(state->case_temp() == doctest::Approx(33.0F));
            CHECK(state->element_current() == doctest::Approx(29.5F));
            CHECK(state->ssr_report_number() == 7U);
            CHECK(state->ssr_report_ms() == 1000U);
            CHECK(state->ssr_on_ms() == 400U);
            CHECK(state->ssr_on_current() == doctest::Approx(30.0F));
            CHECK(state->heater_contactor_closed());
            CHECK(state->main_contactor_closed());
            CHECK(state->set_temp() == doctest::Approx(520.0F));
            CHECK(state->heat_percent() == 50);
            CHECK(state->allowed_commands() == 0x30U);
            CHECK(state->waiting_for_temperature());
            CHECK(state->profile_name()->str() == "anneal.json");
            CHECK(state->step()->str() == "2 of 3");
            CHECK(state->prog_start_ms() == 940000);
            CHECK(state->prog_end_ms() == 1140000);
            CHECK(state->curr_time_ms() == 1000000);
            CHECK(state->fault_code() == 0);
        }

        TEST_CASE("A fault is reported with its code, message, readings and what followed")
        {
            Control::Snapshot snapshot;
            snapshot.state = Control::State::Fault;
            snapshot.fault = Control::FaultCode::SsrStuckOn;
            snapshot.faultRecord.state = Control::State::ManualChecking;
            snapshot.faultRecord.selfTestStep = 3U;
            snapshot.faultRecord.readings.kilnTemp = 500.04F;
            snapshot.faultRecord.readings.caseTemp = 35.0F;
            snapshot.faultRecord.readings.current = 11.8F;

            FurnaceStateData data;
            FillState(snapshot, 0, data);
            CHECK(data.faultCode == 301);
            CHECK(std::string(data.errorMessage.c_str()) ==
                "301 SSR stuck on: current while commanded off (power self-test step 3, kiln 500.0 °C, case 35.0 °C, 11.8 A)");

            // The longest message must fit
            snapshot.fault = Control::FaultCode::NoHeatingCurrent;
            snapshot.followingFault = Control::FaultCode::K2DidNotOpen;
            snapshot.faultRecord.readings.kilnTemp = 1199.9F;
            FillState(snapshot, 0, data);
            CHECK(std::string(data.errorMessage.c_str()).ends_with("; then 403 K2 did not open when tripped"));
        }
    }
}
