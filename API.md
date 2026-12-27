# Furnace API Reference

Complete API documentation for the Furnace HTTP and WebSocket interfaces.

---

## Protocol Overview

The Furnace API uses **FlatBuffers over WebSocket** as the primary protocol for all real-time communication. A small number of HTTP endpoints are retained for specific use cases.

### FlatBuffers Schema

The FlatBuffers schema is defined in `proto/furnace.fbs`. Key message types:

**Client → Server (ClientEnvelope):**
- Commands: `StartCommand`, `StopCommand`, `LoadCommand`, `UnloadCommand`, `SetTempCommand`, `SetModeCommand`, `ClearFaultCommand`, `CalibrateCurrentCommand`, and in the simulator only, `SetTimeScaleCommand`, `PressButtonCommand`, and `SetSimulatedFaultCommand`
- Requests: `HistoryRequest`, `ListProgramsRequest`, `GetProgramRequest`, `SaveProgramRequest`, `DeleteProgramRequest`, `GetPreferencesRequest`, `SavePreferencesRequest`, `GetDebugInfoRequest`, `ListLogsRequest`, `GetLogRequest`

**Server → Client (ServerEnvelope):**
- Broadcasts: `State` (periodic state updates)
- Responses: `Ack`, `HistoryResponse`, `ProgramListResponse`, `ProgramContentResponse`, `PreferencesResponse`, `DebugInfoResponse`, `LogListResponse`, `LogContentResponse`, `Error`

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
| `profile_state` | enum | 0 no program, 1 loaded, 2 running, 3 stopped, 4 completed, 5 checking (power self-test) |
| `manual_state` | enum | 0 off, 1 holding, 2 checking (power self-test) |
| `allowed_commands` | uint | One bit for each command accepted now (see below) |
| `program_name` | string | Loaded program filename |
| `kiln_temp` | float | Current kiln temperature (°C) |
| `set_temp` | float | Target temperature (°C), 0 if there is none |
| `env_temp` | float | Environment/ambient temperature (°C) |
| `case_temp` | float | Controller housing temperature (°C) |
| `heat_percent` | int | Heater duty cycle (0-100%) |
| `element_current` | float | Heating element current (A). It switches with the SSR, so it reads 0 between pulses |
| `current_calibrated` | bool | False until the current sensor has been calibrated |
| `temp_change` | float | Temperature change rate (°C/hour) |
| `step` | string | Current program step (e.g., "2 of 7") |
| `prog_start_ms`, `prog_end_ms` | long | Start and expected end, as Unix timestamps in ms. 0 if no run is in progress. Both move later while a run is stopped or waiting for temperature |
| `curr_time_ms` | long | Current time as a Unix timestamp in ms |
| `waiting_for_temperature` | bool | The profile clock is paused until the kiln is near its target |
| `heater_contactor_closed` | bool | K1, controlled by the firmware |
| `main_contactor_closed` | bool | K2, closed with the ON button at the furnace. Start and Set Temperature are refused while it's open |
| `fault_code` | ushort | 0 if there is no fault |
| `error_message` | string | Fault code and description, when there is a fault |
| `self_test_step` | ubyte | 1 to 4 during the power self-test, otherwise 0 |
| `energy_kwh` | float | Energy used by the current or last run, or manual hold. An estimate from the element current and `Supply_Voltage` |
| `is_restored` | bool | A run was interrupted by a restart and can be resumed: select Profile mode, then start |
| `restored_kiln_temp` | float | Kiln temperature when that run was last saved (°C) |
| `is_simulator` | bool | True if connected to the simulator |
| `time_scale` | float | Current time scale (simulator only, 1.0-100.0) |
| `simulated_faults` | uint | Simulated faults switched on (simulator only), one bit for each `SimulatedFault` |

**Bits of `allowed_commands`:** 1 load, 2 unload, 4 start, 8 set temperature, 16 stop, 32 mode Off, 64 mode Profile, 128 mode Manual, 256 clear fault, 512 calibrate current, 1024 change preferences that affect control. See the state table in [control-architecture.md](firmware/docs/control-architecture.md).

#### Command Acknowledgment
An `Ack` follows each command once the control loop has accepted or refused it, with the command's `request_id`. If `success` is false, `error` gives the reason, and nothing has changed.

### Client → Server Messages

| Command | Description |
|---------|-------------|
| `StartCommand` | Start or resume the loaded program |
| `StopCommand` | Stop heating. A program keeps its place |
| `LoadCommand` | Load a program, and switch to Profile mode |
| `UnloadCommand` | Clear the loaded program |
| `SetTempCommand` | Hold a temperature, in Manual mode |
| `SetModeCommand` | Switch to Off, Profile, or Manual |
| `ClearFaultCommand` | Clear a fault and go to Off |
| `CalibrateCurrentCommand` | Correct the element current from a clamp meter reading in amps (`current`), taken while the SSR is on. Accepted only while heating |
| `SetTimeScaleCommand`, `PressButtonCommand`, `SetSimulatedFaultCommand` | Simulator only |

#### Start

**Start Command Options:**

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `segment` | int | No | Start from specific segment (1-indexed). Skips earlier segments. |
| `minute` | int | No | Start from specific minute into the program. Calculates which segment and adjusts timing. |

Only one of `segment` or `minute` should be provided. If both are provided, `segment` takes precedence. With neither, a stopped program resumes from its place.

#### Load Program

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `program` | string | Yes | Filename of program to load |

Refused while anything is heating. Loading replaces the previous program.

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

#### Press Button (Simulator Only)
Presses ON or OFF at the simulated furnace, which closes or opens the main contactor (K2). ON does nothing during a fault.

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `button` | enum | Yes | 0 OFF, 1 ON |

#### Clear Fault
Refused while the cause is still present. Heating doesn't resume: press ON at the furnace, then select a mode and start again.

### Requests

Each request gets one response with the same `request_id`: the message shown, or an `Error` or a failed `Ack` with the reason.

#### Programs

| Request | Response |
|---------|----------|
| `ListProgramsRequest` | `ProgramListResponse`: name, size, and description of each |
| `GetProgramRequest` (`name`) | `ProgramContentResponse`: the file as saved |
| `SaveProgramRequest` (`name`, `content`) | `Ack`. An invalid program is refused with the reason, and the old one is kept |
| `DeleteProgramRequest` (`name`) | `Ack` |

Up to 32 programs of 10 KB each. Names can have up to 59 letters, digits, spaces, and `. _ -`; `.json` is added if it's missing. Editing or deleting a file doesn't change a program that's already loaded.

#### Preferences

| Request | Response |
|---------|----------|
| `GetPreferencesRequest` | `PreferencesResponse`: all preferences as JSON |
| `SavePreferencesRequest` (`json`) | `Ack`. Send any or all of them, as numbers or text. If one is refused, nothing changes |

[frontend/config.conf](frontend/config.conf) lists every preference with its default and what it does. `MAX_Temperature` can't be set above 1200.

- **Passwords are never sent.** They read as empty, and saving an empty one leaves it unchanged
- Preferences that affect control are refused while heating or checking, and otherwise take effect at once

#### Temperature History

`HistoryRequest` returns a `HistoryResponse` with points oldest first.

| Request field | Type | Description |
|-------|------|-------------|
| `since_ms` | long | Only points after this time. 0 for all |
| `limit` | int | Most points to return. 0 for as many as fit, up to 200 |

If `has_more` is true, ask again with `since_ms` set to the last `timestamp_ms`. `interval_ms` is the time between points, and `max_age_ms` how far back they go: 24 hours.

| Point field | Type | Description |
|-------|------|-------------|
| `timestamp_ms` | long | Unix timestamp in ms |
| `kiln_temp`, `set_temp`, `case_temp` | float | °C. `set_temp` is 0 if there was no target |
| `heat_percent` | int | Average power since the point before |
| `element_current` | float | Average amps since the point before |

`env_temp` and the marker fields aren't recorded.

#### Run Logs

| Request | Response |
|---------|----------|
| `ListLogsRequest` | `LogListResponse`: name and size of each, newest first |
| `GetLogRequest` (`name`, `offset`) | `LogContentResponse`: up to 10 KB from `offset`, and the `size` of the whole log. Ask again from the end of each part until you have it all |

Each run and each manual hold has its own CSV file, named with its start time in UTC, such as `2026-12-27_14-30-05_hardening.csv`. A row is added every `LOG_Window` seconds:

```
time,event,segment,target_c,kiln_c,case_c,power_pct,average_a,kwh
2026-12-27T14:30:05Z,start,1,20.0,20.0,20.0,0,0.0,0.000
2026-12-27T14:30:15Z,,1,21.5,20.9,20.0,50,14.8,0.010
```

- `event` is empty, or one of `start`, `resume`, `segment`, `stop`, `completed`, or `fault` with its code
- `power_pct` and `average_a` are averages since the row before; `kwh` is the total so far
- Rows are written every 5 minutes and at the end of the run, so a power cut can lose the last few
- The oldest logs are deleted to keep `LOG_Files_Limit` files, and a quarter of the storage free

#### Debug Info

`GetDebugInfoRequest` returns a `DebugInfoResponse` with JSON. `VERSION` and `UPTIME_S` are always there; the rest depends on the hardware.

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

## Program File Format

Programs are JSON files containing an array of temperature profile segments.

**Format (JSON):**
```json
{
  "description": "Program description text",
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

**Segment Fields:**
| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `target` | number | Yes | Target temperature in °C (20-1200) |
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

