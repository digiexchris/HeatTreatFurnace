# Furnace Simulator

A C++ simulator for the Heat Treat Furnace that runs on standard Linux x86 systems. It provides both an HTTP server for serving the frontend and a WebSocket server that speaks the same FlatBuffers protocol as the real firmware, allowing frontend development and testing without hardware.

## Building

### Prerequisites

- CMake 3.28.3 or later
- C++23 compatible compiler (GCC 13+, Clang 17+)
- OpenSSL development libraries
- zlib

On Debian/Ubuntu:
```bash
sudo apt install build-essential cmake libssl-dev zlib1g-dev
```

### Build Steps

```bash
# From the repository root
cmake --preset simulator
cmake --build --preset simulator
```

## Running

```bash
# From the repository root
build/simulator/firmware/simulator/furnace_simulator -w frontend/dist -d firmware/simulator/profiles
```

The default directories are relative to the current directory, so pass both.

The simulator will start on port 5173 by default, serving:
- HTTP static files from `frontend/dist/` at `http://localhost:5173/`
- WebSocket endpoint at `ws://localhost:5173/ws`

### Command Line Options

| Option | Description | Default |
|--------|-------------|---------|
| `-p, --port PORT` | Server port | 5173 |
| `-d, --profiles-dir DIR` | Directory containing profile JSON files | profiles/ |
| `-w, --web-root DIR` | Directory containing frontend assets | ../frontend/dist/ |
| `-s, --data-dir DIR` | Keeps preferences, run logs, history, faults, calibration, and an interrupted run through a restart, as flash does on the furnace | not kept |
| `-h, --help` | Show help message | - |

### Example

```bash
# Run on a different port with custom directories
./furnace_simulator -p 8080 -w /path/to/frontend/dist -d /path/to/profiles
```

## Connecting

Open `http://localhost:5173` in your browser (or your configured port). The frontend will automatically connect to the WebSocket endpoint at the same host.

## Time

Like the real furnace, the simulator starts without knowing the time of day. The page gives it the time on connecting. Tick **Internet** in the page's simulator strip to give it internet time instead, as NTP will on the ESP32.

## Profile Files

Profiles are stored as JSON files in the `profiles/` directory. Format:

```json
{
  "description": "Optional description",
  "unit": "C",
  "segments": [
    {
      "target": 100,
      "ramp_time": { "hours": 0, "minutes": 5, "seconds": 0 },
      "dwell_time": { "hours": 0, "minutes": 1, "seconds": 0 }
    }
  ]
}
```

| Field | Type | Description |
|-------|------|-------------|
| `description` | string | Optional description |
| `segments` | array | List of temperature segments |
| `segments[].target` | number | Target temperature in degrees C |
| `segments[].ramp_time` | object | Time to reach the target |
| `segments[].dwell_time` | object | Time to hold at the target |

## Features

### Frontend Serving

The simulator serves the frontend directly:
- Serves static files from `frontend/dist/` (or custom `--web-root`)
- Handles HTML, JS, CSS, PNG, and other common web assets
- Automatic MIME type detection
- Path traversal protection

### Simulated Furnace

The firmware's own control loop runs against a simulated kiln, so the PID, power self-test, and safety checks are the real ones. The simulation has:
- Element heating and heat loss, levelling off at about 1450 °C
- Case temperature, board temperature, contactors K1 and K2, the SSR, and element current

K2 starts open, as on the real furnace. Press ON in the page header before starting anything.

### Lid

Tick **Lid open** in the page header to open the lid. A run or manual hold pauses, and carries on 2 seconds after the lid closes. With the lid open, the kiln cools 8 times faster.

### Simulated Faults

Open **Faults** in the page header to switch faults on and off: failed or displaced thermocouples, an overheated case, a stuck SSR or contactor, a failed element, and a front panel START button that has been stuck since startup. Switch the fault off before clearing it in the UI. The no-rise fault for a displaced thermocouple takes 15 simulated minutes at full power, or 30 below 250 °C, so speed up time first.

The lid switch can chatter or be disconnected, which both read as an open lid. "Contacts disagree" means the lid reads closed while its other contact keeps K1's coil off, which the self-test finds as fault 401.

### Front Panel

"Front Panel" beside the other simulator controls opens a stand-in for the screen, knob, and buttons at `/panel`. The picture comes from the same code as on the real furnace, pixel for pixel. It works in real time, whatever the simulation speed.

- `GET /api/panel` returns the screen: `pixels` in hexadecimal, a byte for every 8 pixels down, plus its `text` and `isDimmed`
- `POST /api/panel/left`, `right`, `press`, `start`, or `stop` uses it

Only the simulator has these addresses.

### Conditions

Open **Conditions** in the page header to change what the furnace is like. Values return to normal when the simulator starts.

| Condition | Normal | What it's for |
|---|---|---|
| Room temperature | 20 °C | A hot start, and a furnace that can't cool to the start temperature |
| Line voltage | 100% | Current follows it, and power follows its square |
| Element wear | 0% | Less current, for the reminder at 10% and the limits at 30% |
| Heater power | 100% | Half makes the furnace fall behind its ramps |
| Heat needed to warm up | 100% | Lighter or heavier furnaces, for tuning the PID and choosing a window |
| SSR switching time | 0 ms | Besides the wait for the mains to cross zero, up to 8.3 ms. Preferences allow 20 ms in all |
| K1 switching time | 100 ms | Preferences allow 250 ms |
| K2 switching time | 50 ms | How long it takes to drop out |

Element current also falls as the elements heat up, following the resistance table in [Kanthal's A-1 datasheet](https://www.kanthal.com/en/products/material-datasheets/wire/resistance-heating-wire-and-resistance-wire/kanthal-a-1/):

| Temperature | Up to 400 °C | 500 °C | 600 to 700 °C | 800 to 900 °C | 1000 to 1300 °C | 1400 °C |
|---|---|---|---|---|---|---|
| Resistance, compared with cold | 1.00 | 1.01 | 1.02 | 1.03 | 1.04 | 1.05 |

The elements are taken to be as hot as the kiln. Real ones run hotter while they're on.

### Time Scaling

Use the slider in the page header to run up to 100 times faster. This runs more control cycles, not longer ones, so the results are the same at every speed.

### State Broadcasting

The simulator broadcasts furnace state to all connected clients at regular intervals (default 500ms), including:
- Current temperatures (kiln, case, environment)
- Heater output percentage
- Profile progress
- Mode, faults, and the commands currently allowed

### Storage

Saving or deleting a profile in the UI changes the files in `--profiles-dir`. Everything else goes in `--data-dir`, under `logs/` and `state/`. To try recovery after a power cut, pass `--data-dir`, kill the simulator during a run, and start it again: choose Profile mode, press ON, then Start.

### Firmware update

Uploading a `.bin` file on the System page restarts the firmware and drops K2, while the kiln keeps its heat and cools for two seconds. Faults you switched on stay on.

### Browser Tests

`frontend/e2e/` runs the main scenarios in `bdd/` against this simulator. Each test title is a scenario's name.

```bash
cmake --build --preset simulator
cd frontend && npm ci && npm run build
npm run e2e
```

Outside the dev container, install the browser first: `npx playwright install --with-deps --only-shell chromium`.

## Configuration

Set the PID, limits, and timing in the UI under Preferences. Edit `src/SimulatorConfig.hpp` to adjust:
- Thermal parameters (heater power, cooling coefficient, element current)
- Timing intervals
- Default port and paths

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                        Browser                              │
│                                                             │
│  GET /* ──────► Static files (HTML, JS, CSS, images)        │
│  WS /ws ──────► WebSocket (FlatBuffers protocol)            │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
        FurnaceMessageHandler (from lib): decodes, encodes
              │ commands                  ▲ replies, snapshot
              ▼                           │
                     Mailbox (from lib)
              │                           ▲
              ▼                           │
        ControlLoop (from lib): one cycle every 100 ms
              │ SSR, K1, K2 hold          ▲ readings
              ▼                           │
                  SimulatedFurnace
```

## Limitations

- A firmware upload is checked and followed by a reboot, but the same firmware keeps running
- Wi-Fi, time server, login, and debug log preferences are stored but do nothing
