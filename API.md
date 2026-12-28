# Furnace API Reference

Complete API documentation for the Furnace HTTP and WebSocket interfaces.

---

## Protocol Overview

The Furnace API uses **FlatBuffers over WebSocket** as the primary protocol for all real-time communication. A small number of HTTP endpoints are retained for specific use cases.

### FlatBuffers Schema

The FlatBuffers schema is defined in `proto/furnace.fbs`. Key message types:

**Client → Server (ClientEnvelope):**
- Commands: `StartCommand`, `JumpCommand`, `StopCommand`, `LoadCommand`, `UnloadCommand`, `SetTempCommand`, `SetModeCommand`, `ClearFaultCommand`, `CalibrateCurrentCommand`, `LearnCurrentCommand`, `DismissDriftCommand`, and in the simulator only, `SetTimeScaleCommand`, `PressButtonCommand`, `SetLidCommand`, `SetInternetCommand`, `SetSimulatedFaultCommand`, and `SetSimulatedConditionCommand`
- Requests: `HistoryRequest`, `ListProfilesRequest`, `GetProfileRequest`, `SaveProfileRequest`, `DeleteProfileRequest`, `GetPreferencesRequest`, `SavePreferencesRequest`, `GetBackupRequest`, `RestoreBackupRequest`, `GetDebugInfoRequest`, `ListLogsRequest`, `GetLogRequest`

**Server → Client (ServerEnvelope):**
- Broadcasts: `State` (periodic state updates)
- Responses: `Ack`, `HistoryResponse`, `ProfileListResponse`, `ProfileContentResponse`, `PreferencesResponse`, `BackupResponse`, `DebugInfoResponse`, `LogListResponse`, `LogContentResponse`, `Error`

Each envelope includes a `request_id` for matching requests to responses.

### Retained HTTP Endpoints

Only the following HTTP endpoints are available:

| Method | Endpoint | Purpose |
|--------|----------|---------|
| POST | `/api/stop` | Emergency stop (HTTP fallback for safety) |
| POST | `/update-firmware` | Firmware upload |

All other API operations use FlatBuffers over WebSocket.

---

## WebSocket API

### Endpoint

```
ws://[host]:3000/ws
```

**Note:** Set `ws.binaryType = 'arraybuffer'` for FlatBuffers mode.

### Server → Client Messages

#### State Update (FlatBuffers)
Sent on connect and periodically during operation. In FlatBuffers mode, this is a `ServerEnvelope` containing a `State` message.

| Field | Type | Description |
|-------|------|-------------|
| `mode` | enum | 0 Off, 1 Fault, 2 Profile, 3 Manual |
| `profile_state` | enum | 0 no profile, 1 loaded, 2 running, 3 stopped, 4 completed, 5 checking (power self-test) |
| `manual_state` | enum | 0 off, 1 holding, 2 checking (power self-test) |
| `allowed_commands` | uint | One bit for each command accepted now (see below) |
| `profile_name` | string | Loaded profile filename |
| `kiln_temp` | float | Current kiln temperature (°C) |
| `set_temp` | float | Target temperature (°C), 0 if there is none |
| `board_temp` | float | Temperature of the controller's circuit board (°C). It sits near the case, so it's warmer than the room |
| `case_temp` | float | Controller housing temperature (°C) |
| `heat_percent` | int | Heater duty cycle (0-100%) |
| `element_current` | float | Heating element current (A): the last one measured while the SSR was on during a run or hold, otherwise what the sensor reads now |
| `ssr_report_number`, `ssr_report_ms`, `ssr_on_ms`, `ssr_on_current` | uint32, float | The SSR's latest whole windows, covering at least a second: how long they lasted, the time on, and the current while on (A). The number changes with each report, and is 0 before the first |
| `last_fault_code` | uint16 | The latest fault since startup, even if it has been cleared. 0 if none |
| `equipment` | Equipment | From the `Equipment_Type` preference: Furnace, Kiln, or Oven |
| `current_calibrated` | bool | False until the current sensor has been calibrated |
| `temp_change` | float | Temperature change rate (°C/hour) |
| `step` | string | Current profile step (e.g., "2 of 7") |
| `prog_start_ms`, `prog_end_ms` | long | Start and expected end, as Unix timestamps in ms. 0 if no run is in progress, or if the furnace doesn't know the time. Both move later while a run is stopped or waiting for temperature |
| `curr_time_ms` | long | Current time as a Unix timestamp in ms, or 0 if the furnace doesn't know it. See [Time](#time) |
| `clock_ms` | long | The furnace's own clock, which always runs. See [Time](#time) |
| `time_source` | TimeSource | What told the furnace the time: None, Browser, or Internet |
| `simulated_internet` | bool | Simulator only: whether it gives the furnace the time from the internet |
| `waiting_for_temperature` | bool | The profile clock is paused until the kiln is near its target |
| `heater_contactor_closed` | bool | K1, controlled by the firmware |
| `main_contactor_closed` | bool | K2, closed with the ON button at the furnace. Start and Set Temperature are refused while it's open |
| `fault_code` | ushort | 0 if there is no fault |
| `error_message` | string | When there is a fault, such as "Error 202: Case thermocouple fault: open circuit". Uses the word for the equipment |
| `self_test_step` | ubyte | 1 to 4 during the power self-test, otherwise 0 |
| `energy_kwh` | float | Energy used by the current or last run, or manual hold. An estimate from the element current and `Supply_Voltage` |
| `voltage_known` | bool | `Supply_Voltage` has been entered. Without it, every kW and kWh is 0 |
| `learning_current` | bool | Heating at a temperature whose element current isn't known yet, so `energy_kwh` may still change a little |
| `ageing_percent` | float | Change in element current since calibration, averaged over the latest runs. Negative is less current |
| `drift_percent` | int16 | Tell the user that the element current has changed by this much: 10, 20, -10... 0 if there's nothing to tell |
| `power_kw` | float | Average power now. 0 until the current sensor is calibrated |
| `start_ms` | long | When the run or manual hold began, or 0 if unknown |
| `run_time_s`, `run_waiting_s` | uint | Real time since the run's first start, and the part of it spent waiting for the furnace |
| `run_ended` | bool | Stopped for over an hour, so Start begins a new run |
| `hold_time_s` | uint | Real time since the manual hold began, or how long it lasted |
| `last_run` | LastRun | The loaded profile's last run that is over: `time_s`, `has_energy`, `energy_kwh`, `end_ms` (0 if unknown), and `edited` if the profile was saved again since. Missing if there hasn't been one. Also in each `ProfileInfo`, with `length_s` and `highest_temp`, which are 0 if the file isn't a valid profile |
| `is_restored` | bool | A run was interrupted by a restart and can be resumed: select Profile mode, then start |
| `restored_kiln_temp` | float | Kiln temperature when that run was last saved (°C) |
| `place_s` | uint | The place in the loaded profile, in seconds from its start. Start begins here |
| `profile_length_s` | uint | Length of the loaded profile (seconds) |
| `place_segment` | ubyte | Segment of that place, from 1. 0 if no profile is loaded |
| `has_stopped_place`, `stopped_place_s` | bool, uint | Where a stopped run would resume, even if the place has been moved since |
| `lid_open` | bool | The lid is open, so Start and Set temp are refused |
| `pause_left_s` | uint | While paused, seconds until the run or hold stops for good |
| `lid_timed_out` | bool | The last run or hold stopped because the lid was open for too long |
| `lid_switch_fitted` | bool | From the `Lid_Switch_Fitted` preference. If false, `lid_open` is always false |
| `is_simulator` | bool | True if connected to the simulator |
| `time_scale` | float | Current time scale (simulator only, 1.0-100.0) |
| `simulated_faults` | uint | Simulated faults switched on (simulator only), one bit for each `SimulatedFault` |
| `simulated_conditions` | [float] | What the simulated furnace is like (simulator only), one for each `SimulatedCondition` |

**Bits of `allowed_commands`:** 1 load, 2 unload, 4 start, 8 set temperature, 16 stop, 32 mode Off, 64 mode Profile, 128 mode Manual, 256 clear fault, 512 calibrate current, 1024 change preferences that affect control, 2048 jump, 4096 learn the element current again. See the state table in [control-architecture.md](firmware/docs/control-architecture.md).

#### Command Acknowledgment
An `Ack` follows each command once the control loop has accepted or refused it, with the command's `request_id`. If `success` is false, `error` says why and what to do first, and nothing has changed. Temperatures in it are in °C.

### Client → Server Messages

| Command | Description |
|---------|-------------|
| `StartCommand` | Start or resume the loaded profile at its current place |
| `JumpCommand` | Move the place in the loaded profile. During a run it goes there at once |
| `StopCommand` | Stop heating. A profile keeps its place |
| `LoadCommand` | Load a profile, and switch to Profile mode |
| `UnloadCommand` | Clear the loaded profile |
| `SetTempCommand` | Hold a temperature, in Manual mode |
| `SetModeCommand` | Switch to Off, Profile, or Manual |
| `ClearFaultCommand` | Clear a fault and go to Off |
| `LearnCurrentCommand` | New elements were fitted: keep the sensor's calibration, but learn their current again. Refused until it has been calibrated |
| `DismissDriftCommand` | Hide `drift_percent` until the next step of 10% |
| `CalibrateCurrentCommand` | Correct the element current from a clamp meter reading in amps (`current`), taken while the SSR is on. Accepted only while heating |
| `SetTimeScaleCommand`, `PressButtonCommand`, `SetLidCommand`, `SetSimulatedFaultCommand`, `SetSimulatedConditionCommand` | Simulator only |

#### Start

`StartCommand` has no options. It starts at the current place, which `JumpCommand` sets.

#### Jump

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `seconds` | uint | Yes | Seconds from the start of the profile. Refused at or past its end |

A jump during a run, or while paused, stays in the same run. After Stop, Start carries on with the same run, unless the new place is in the first 20% of the profile.

#### Set Lid (simulator only)

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `open` | bool | Yes | Open or close the simulated lid |

#### Load Profile

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `profile` | string | Yes | Filename of profile to load |

Refused while anything is heating. Loading replaces the previous profile.

#### Set Target Temperature

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `temperature` | float | Yes | Target temperature in °C |

Only accepted in Manual mode. The furnace holds the temperature until Stop, a mode change, or a fault.

#### Set Time Scale (Simulator Only)
Sets the simulation speed multiplier. Only available when connected to the simulator.

**FlatBuffers:** `SetTimeScaleCommand`

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `time_scale` | float | Yes | Simulation speed (1.0 to 100.0) |

**Behavior:**
- Changes how fast simulated time advances relative to real time
- At 10x, one real second equals 10 simulated seconds
- Affects all timestamps in state updates and history
- The frontend uses simulated time for the "Now" marker when connected to simulator

#### Set Internet (Simulator Only)

`SetInternetCommand` (`connected`) starts or stops giving the furnace the time from the internet, as NTP will on the ESP32.

#### Press Button (Simulator Only)
Presses ON or OFF at the simulated furnace, which closes or opens the main contactor (K2). ON does nothing during a fault.

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `button` | enum | Yes | 0 OFF, 1 ON |

#### Clear Fault
Refused while the cause is still present. Heating doesn't resume: press ON at the furnace, then select a mode and start again.

### Requests

Each request gets one response with the same `request_id`: the message shown, or an `Error` or a failed `Ack` with the reason.

#### Profiles

| Request | Response |
|---------|----------|
| `ListProfilesRequest` | `ProfileListResponse`: name, size, and description of each |
| `GetProfileRequest` (`name`) | `ProfileContentResponse`: the file as saved |
| `SaveProfileRequest` (`name`, `content`) | `Ack`. An invalid profile is refused with the reason, and the old one is kept |
| `DeleteProfileRequest` (`name`) | `Ack` |

Up to 32 profiles of 10 KB each. Names can have up to 59 letters, digits, spaces, and `. _ -`; `.json` is added if it's missing. Editing or deleting a file doesn't change a profile that's already loaded: load it again to use the changes.

#### Preferences

| Request | Response |
|---------|----------|
| `GetPreferencesRequest` | `PreferencesResponse`: all preferences as JSON |
| `SavePreferencesRequest` (`json`) | `Ack`. Send any or all of them, as numbers or text. If one is refused, nothing changes |
| `GetBackupRequest` | `BackupResponse`: the sensor calibration, element current curve, and last runs, each as text with a checksum. A backup also needs the preferences and profiles |
| `RestoreBackupRequest` (`preferences`, `calibration`, `elements`, `last_runs`, `check_only`) | `Ack`. Checks everything first, and changes nothing if any of it is refused or `check_only` is set. Save the profiles before this, because a last run needs its profile. Refused while heating |

[frontend/config.conf](frontend/config.conf) lists every preference with its default and what it does. `MAX_Temperature` can't be set above 1200.

- **Passwords are never sent.** They read as empty, and saving an empty one leaves it unchanged
- Preferences that affect control are refused while heating or checking, and otherwise take effect at once

#### Time

The furnace has no battery, so it forgets the time of day when it restarts. It works fully without it:

- **Clock seconds** always go up, even across restarts. History and logs are recorded in them, so they're always in order. Each startup begins at least 10 minutes after the last thing recorded before it
- **`SetClockCommand` (`time_ms`)** gives it the time, as a Unix timestamp in ms. The page sends it each time it connects. The furnace uses the first one after a startup, and ignores times outside 2026 to 2100
- **Internet time** replaces a browser's, and a browser never replaces it
- **`startups`**, in history and log responses, lists up to 32 startups, oldest first. The last is the current one. For each, `start_s` is the clock when it began, and `zero_ms` the time of day when the clock was at 0, or 0 if it never knew. So the date of anything recorded in it is `zero_ms + 1000 × clock seconds`

If a startup never knew the time, nobody can tell how long the furnace was off after it. The page joins it on with a gap marked "Restarted, time off unknown".

All times are in UTC. The page shows them in the viewer's time zone.

#### Temperature History

`HistoryRequest` returns a `HistoryResponse` with points oldest first.

| Request field | Type | Description |
|-------|------|-------------|
| `after_s` | uint | Only points after this, in clock seconds. 0 for all |
| `limit` | int | Most points to return. 0 for as many as fit, up to 200 |

If `has_more` is true, ask again with `after_s` set to the last `clock_s`. `interval_ms` is the time between points, and `max_age_ms` how far back they go: 24 hours.

| Point field | Type | Description |
|-------|------|-------------|
| `clock_s` | uint | When it was recorded, in clock seconds. See [Time](#time) |
| `kiln_temp`, `set_temp`, `case_temp` | float | °C. `set_temp` is 0 if there was no target |
| `heat_percent` | int | Average power since the point before |
| `element_current` | float | Average amps since the point before |
| `has_place`, `place_s` | bool, uint | Whether a run was in progress, stopped, paused, or completed, and how far into the profile it was |
| `waiting` | bool | The profile was waiting for the furnace to catch up |
| `lid_open` | bool | The lid was open |

The marker fields aren't recorded.

#### Run Logs

| Request | Response |
|---------|----------|
| `ListLogsRequest` | `LogListResponse`: name, size, and start time of each, newest first. The start is empty if it isn't known |
| `GetLogRequest` (`name`, `offset`) | `LogContentResponse`: up to 10 KB from `offset`, and the `size` of the whole log. Ask again from the end of each part until you have it all. It includes `startups`, to work out the times of rows that have none |

Each run and each manual hold has its own CSV file, numbered in order, such as `00012_hardening.csv`. A log downloaded from the page has its date in the name too, if it's known. A row is added every `LOG_Window` seconds:

```
time,clock_s,event,segment,target_c,kiln_c,case_c,power_pct,average_a,kwh,place_s,waiting,firmware
2026-12-27T14:30:05Z,605,start,1,20.0,20.0,20.0,0,0.0,0.000,0,0,1.2.0
2026-12-27T14:30:15Z,615,,1,21.5,20.9,20.0,50,14.8,0.010,10,0,
```

- `time` is in UTC, and empty if the furnace didn't know it yet. `clock_s` is always there. The page fills in what it can when you view or download a log
- `event` is empty, or one of `start`, `resume`, `segment`, `jump`, `lid open`, `stop`, `completed`, or `fault` with its code
- `power_pct` and `average_a` are averages since the row before; `kwh` is the total so far
- `place_s` is how far into the profile it is, empty for a manual hold. `waiting` is 1 while the profile waits for the furnace to catch up
- Rows are written every 5 minutes and at the end of the run, so a power cut can lose the last few
- The oldest logs are deleted to keep `LOG_Files_Limit` files, and a quarter of the storage free

#### Debug Info

`GetDebugInfoRequest` returns a `DebugInfoResponse` with JSON. `VERSION` and `UPTIME_S` are always there; the rest depends on the hardware. The System page leaves out what's missing.

| Name | Meaning |
|---|---|
| `VERSION`, `UPTIME_S` | Firmware version, and seconds since startup |
| `WIFI`, `IP_ADDRESS`, `MAC_ADDRESS` | Network, as text |
| `WATCHDOG` | State of the external watchdog, as text |
| `TOTAL_KB`, `USED_KB` | Storage |
| `FREE_HEAP`, `SMALLEST_HEAP`, `LARGEST_HEAP` | Memory in bytes: free now, least free since startup, and largest free block |
| `CHIP_MODEL`, `CHIP_REV`, `CHIP_CORES`, `CPU_FREQ`, `SDK_VERSION` | The chip, its speed in MHz, and the ESP-IDF version |

---

## HTTP API

For scripts, and for the UI's firmware upload. Failures return an error status and `{ "success": false, "error": "reason" }`. Browsers' requests from other websites get `403`.

#### Stop

```bash
curl -X POST http://furnace/api/stop
```

Stops heating, as the Stop button does: a profile keeps its place, and a manual hold ends. It succeeds even if nothing is heating.

**Response:** `{ "success": true }`, or `503` if too many commands are waiting. Stopping takes effect within one control cycle, 100 ms.

#### Upload Firmware

```bash
curl --data-binary @furnace.bin -H "Content-Type: application/octet-stream" http://furnace/update-firmware
```

The body is the `.bin` file itself, not a form.

| Response | Meaning |
|---|---|
| `200` | `{ "success": true, "message": "Update successful. The furnace is rebooting" }`, sent before it reboots. K2 drops out, so someone must press ON at the furnace before it can heat again |
| `400` | Not an ESP32 firmware file |
| `409` | The mode isn't Off |
| `413` | Too large |

The simulator checks the file and reboots, but keeps running the same firmware.

## Profile File Format

Profiles are JSON files containing an array of segments.

**Format (JSON):**
```json
{
  "description": "Profile description text",
  "unit": "C",
  "start_temp": 20,
  "segments": [
    {
      "target": 93,
      "ramp_time": { "hours": 1, "minutes": 0, "seconds": 0 },
      "dwell_time": { "hours": 1, "minutes": 0, "seconds": 0 }
    },
    {
      "target": 260,
      "ramp_time": { "hours": 2, "minutes": 0, "seconds": 0 },
      "dwell_time": { "hours": 0, "minutes": 0, "seconds": 0 }
    }
  ]
}
```

[docs/user/profile-format.md](docs/user/profile-format.md) has the full format, with its limits and messages. The page and the firmware check every file the same way, and refuse names they don't know.

- `unit` is required: `"C"` or `"F"`, for every temperature in the file
- `start_temp` is optional: the temperature that the first ramp starts from, 20°C by default. The furnace goes there first, as fast as it can
- `wait_within` is optional: how close the furnace must be to its target before the profile's clock runs, at least 3°C, or 0 to never wait. Without it, the `Profile_Wait` preference applies

**Segment Fields:**
| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `target` | number | Yes | Target temperature, from 20°C to the `MAX_Temperature` preference |
| `ramp_time` | object | Yes | Time to reach target temperature |
| `dwell_time` | object | Yes | Time to hold at target temperature |

**Time Object:**
| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `hours` | number | No | Hours (default: 0) |
| `minutes` | number | No | Minutes (default: 0) |
| `seconds` | number | No | Seconds (default: 0) |

**Example:**
```json
{
  "description": "Cone 06 bisque firing",
  "unit": "C",
  "segments": [
    {
      "target": 93,
      "ramp_time": { "hours": 1, "minutes": 0, "seconds": 0 },
      "dwell_time": { "hours": 1, "minutes": 0, "seconds": 0 }
    },
    {
      "target": 260,
      "ramp_time": { "hours": 2, "minutes": 0, "seconds": 0 },
      "dwell_time": { "hours": 0, "minutes": 0, "seconds": 0 }
    },
    {
      "target": 537,
      "ramp_time": { "hours": 2, "minutes": 0, "seconds": 0 },
      "dwell_time": { "hours": 0, "minutes": 30, "seconds": 0 }
    },
    {
      "target": 1000,
      "ramp_time": { "hours": 3, "minutes": 0, "seconds": 0 },
      "dwell_time": { "hours": 0, "minutes": 15, "seconds": 0 }
    }
  ]
}
```

**Constraints:**
- Max file size: 10KB
- Max filename: 59 characters, plus `.json`
- Allowed characters: A-Z, a-z, 0-9, `.`, `_`
- Must end with `.json`
- Max temperature: 1200°C
- All time values must be non-negative numbers

---

## Error Handling

HTTP errors return appropriate status codes:

| Code | Meaning |
|------|---------|
| 200 | Success |
| 400 | Bad request (invalid parameters) |
| 404 | Resource not found |
| 413 | File too large |
| 500 | Server error |

WebSocket errors are sent as `error` type messages.

