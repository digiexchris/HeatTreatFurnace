#include <doctest/doctest.h>
#include <iterator>
#include <set>
#include <string>
#include <tuple>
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
                {Control::State::ProfilePaused, Mode::Profile, ProfileState::Paused, ManualState::Off},
                {Control::State::ProfileStopped, Mode::Profile, ProfileState::Stopped, ManualState::Off},
                {Control::State::ProfileCompleted, Mode::Profile, ProfileState::Completed, ManualState::Off},
                {Control::State::ManualIdle, Mode::Manual, ProfileState::None, ManualState::Off},
                {Control::State::ManualChecking, Mode::Manual, ProfileState::None, ManualState::Checking},
                {Control::State::ManualHolding, Mode::Manual, ProfileState::None, ManualState::On},
                {Control::State::ManualPaused, Mode::Manual, ProfileState::None, ManualState::Paused},
                {Control::State::Fault, Mode::Fault, ProfileState::None, ManualState::Off},
            };

            CHECK(std::size(rows) == static_cast<std::size_t>(Control::State::Fault) + 1U);
            std::set<std::tuple<Mode, ProfileState, ManualState>> combinations;

            for (const Row& row : rows)
            {
                CAPTURE(static_cast<int>(row.state));
                CHECK(combinations.insert({row.mode, row.profile, row.manual}).second);
                Control::Snapshot snapshot;
                snapshot.state = row.state;
                FurnaceStateData state;
                FillState(snapshot, 0, Text::Equipment::Furnace, state);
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
            snapshot.placeSegment = 4U;
            snapshot.readings.boardTemp = 41.0F;
            snapshot.faultRecord.code = Control::FaultCode::KilnTooHot;
            snapshot.calibration.isCalibrated = true;
            snapshot.isLearningCurrent = true;
            snapshot.elements.ageing = -0.05F;
            snapshot.place.runTime = Control::Millis{71000};
            snapshot.place.waitTime = Control::Millis{12000};
            snapshot.place.isEnded = true;
            snapshot.holdTime = Control::Millis{33000};
            snapshot.stoppedAt = Control::Millis{44000};
            snapshot.pauseTimeLeft = Control::Millis{55000};
            snapshot.isLidClosed = false;
            snapshot.hasLidTimedOut = true;

            FurnaceStateData data;
            FillState(snapshot, 1000000, Text::Equipment::Furnace, data);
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
            CHECK(state->board_temp() == doctest::Approx(41.0F));
            CHECK(state->last_fault_code() == 101);
            CHECK(state->current_calibrated());
            CHECK(state->learning_current());
            CHECK(state->ageing_percent() == doctest::Approx(-5.0F));
            CHECK(state->place_s() == 60U);
            CHECK(state->profile_length_s() == 200U);
            CHECK(state->place_segment() == 4U);
            CHECK(state->run_time_s() == 71U);
            CHECK(state->run_waiting_s() == 12U);
            CHECK(state->run_ended());
            CHECK(state->hold_time_s() == 33U);
            CHECK(state->has_stopped_place());
            CHECK(state->stopped_place_s() == 44U);
            CHECK(state->pause_left_s() == 55U);
            CHECK(state->lid_open());
            CHECK(state->lid_switch_fitted());
            CHECK(state->lid_timed_out());

            snapshot.isLidSwitchFitted = false;
            FillState(snapshot, 0, Text::Equipment::Furnace, data);
            CHECK_FALSE(data.isLidSwitchFitted);
            CHECK(data.progStartMs == 0); // The time isn't known
            CHECK(data.progEndMs == 0);
        }

        TEST_CASE("Nothing is left from the state before")
        {
            Control::Snapshot busy;
            busy.state = Control::State::Fault;
            busy.fault = Control::FaultCode::CaseTooHot;
            busy.segment = 1U;
            busy.segmentCount = 3U;
            busy.hasTarget = true;
            busy.targetTemp = 500.0F;
            busy.selfTestStep = Control::PowerSelfTest::Step::SsrBlocks;
            FurnaceStateData data;
            FillState(busy, 1000000, Text::Equipment::Furnace, data);
            CHECK(data.step == "1 of 3");
            CHECK(data.progStartMs != 0);
            CHECK(data.selfTestStep == Control::PowerSelfTest::GetNumber(Control::PowerSelfTest::Step::SsrBlocks));
            CHECK(data.selfTestStep != 0U);

            FillState(Control::Snapshot{}, 1000000, Text::Equipment::Furnace, data);
            CHECK(data.mode == ::Furnace::FurnaceMode::Off);
            CHECK(data.step.empty());
            CHECK(data.progStartMs == 0);
            CHECK(data.progEndMs == 0);
            CHECK(data.errorMessage.empty());
            CHECK(data.setTemp == 0.0F);
            CHECK(data.selfTestStep == 0U);
        }

        TEST_CASE("Only faults where power may still be on ask for the disconnect")
        {
            using Control::FaultCode;
            for (const FaultCode code : {FaultCode::SsrStuckOn, FaultCode::K1NotBlocking, FaultCode::K1DidNotOpen, FaultCode::K2DidNotOpen})
            {
                CHECK(IsPowerStuck(code));
            }
            for (const FaultCode code : {FaultCode::None, FaultCode::KilnTooHot, FaultCode::CaseTooHot, FaultCode::KilnThermocouple, FaultCode::NoHeatingCurrent})
            {
                CHECK_FALSE(IsPowerStuck(code));
            }
        }

        TEST_CASE("A last run's energy needs both the line voltage and a calibration")
        {
            Storage::LastRun run;
            run.time = Control::Millis{65000};
            run.charge = 15000.0;
            run.endTimeMs = 7;
            run.isEdited = true;
            run.isCurrentCalibrated = true;
            const LastRunData known = Describe(run, 240.0F);
            CHECK(known.hasEnergy);
            CHECK(known.energy == doctest::Approx(1.0F));
            CHECK(known.timeSeconds == 65U);
            CHECK(known.endTimeMs == 7);
            CHECK(known.isEdited);
            CHECK_FALSE(Describe(run, 0.0F).hasEnergy);
            run.isCurrentCalibrated = false;
            CHECK_FALSE(Describe(run, 240.0F).hasEnergy);
            CHECK(Describe(run, 240.0F).energy == 0.0F);
        }

        TEST_CASE("A fault is reported with its code, message, and what followed")
        {
            using Control::FaultCode;
            struct Row
            {
                FaultCode fault;
                FaultCode following;
                Text::Equipment equipment;
                const char* message;
            };
            const Row rows[] = {
                {FaultCode::CaseTooHot, FaultCode::None, Text::Equipment::Furnace, "Error 103: Case over maximum temperature"},
                {FaultCode::CaseThermocouple, FaultCode::None, Text::Equipment::Furnace, "Error 202: Case thermocouple fault: open circuit"},
                {FaultCode::KilnThermocouple, FaultCode::None, Text::Equipment::Oven, "Error 201: Oven thermocouple fault: shorted to ground"},
                {FaultCode::KilnTooHot, FaultCode::K2DidNotOpen, Text::Equipment::Kiln,
                 "Error 101: Kiln over maximum temperature. Then Error 403: Main contactor (K2) did not open when tripped. Switch off at the disconnect now."},
                {FaultCode::SsrStuckOn, FaultCode::None, Text::Equipment::Furnace,
                 "Error 301: SSR stuck on: current while commanded off. Switch off at the disconnect now."},
                // The longest must fit
                {FaultCode::NoHeatingCurrent, FaultCode::K2DidNotOpen, Text::Equipment::Furnace,
                 "Error 302: No or low current while commanded on: failed element, open circuit, SSR stuck off, or current sensor. "
                 "Then Error 403: Main contactor (K2) did not open when tripped. Switch off at the disconnect now."},
            };

            for (const Row& row : rows)
            {
                Control::Snapshot snapshot;
                snapshot.state = Control::State::Fault;
                snapshot.fault = row.fault;
                snapshot.followingFault = row.following;
                snapshot.faultRecord.readings.kilnError = Control::SensorError::ShortToGround;
                snapshot.faultRecord.readings.caseError = Control::SensorError::OpenCircuit;
                FurnaceStateData data;
                FillState(snapshot, 0, row.equipment, data);
                CHECK(data.faultCode == static_cast<uint16_t>(row.fault));
                CHECK(static_cast<int>(data.equipment) == static_cast<int>(row.equipment));
                CHECK(std::string(data.errorMessage.c_str()) == row.message);
            }
        }
    }
}
