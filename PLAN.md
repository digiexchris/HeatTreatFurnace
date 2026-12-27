# Completion Plan

Edit this file freely: reorder, delete, or annotate anything. Items marked **DECIDE** have a default that will be used unless you change it.

## Context

The state machine, PID, message codec, simulator shell, and frontend exist, but they don't yet add up to a furnace that can run a profile. This plan replaces the event-driven state machine with a fixed control cycle ([control-architecture.md](firmware/docs/control-architecture.md)), finishes the shared library, proves it end to end in the simulator, builds the ESP32 app on the same code, then adds the pending UI features.

Decisions made so far:

- ESP-IDF v5.5.7, pinned in the dev container Dockerfiles
- Hardware: classic ESP32; MAX31855 thermocouples on the kiln and the case; two 3-phase contactors and a 3-phase SSR with their poles chained; feedback from both contactors; element current sensor; TPS3431 watchdog chip
- 240 V supply with two live conductors
- Maximum temperature 1200°C
- Manual mode holds a set temperature until the user turns it off, with no profile
- Scope: simulator, ESP32, and the `frontend/PLAN_SPA.md` roadmap
- Heater contactor (K1): closed by the firmware while a run or manual hold is active
- Main contactor (K2): switched by ON and OFF buttons at the furnace, and tripped by a fault. ON only works while the ESP32 has no fault and the watchdog hasn't tripped. A watchdog trip latches in hardware until RESET is pressed at the furnace. The ESP32 is powered from ahead of K2, so the UI survives a trip. Pressing ON is needed only after it has opened, so profiles can be stopped, swapped, and started remotely
- **Power self-test before heating:** switch the SSR and K1 in turn and measure the current, to prove that each one can cut the power. It runs at every start, resume, and manual hold, and closes K1 only once, so it adds no wear
- **SSR checked while heating:** current must appear when it switches on and stop when it switches off, within a configurable 250 ms
- Every fault has a code and message, saved to flash with the readings at the time
- A fault goes to a Fault state, which refuses everything except Clear Fault. Clearing it goes to Off, with the program and its place kept. It survives a reboot
- The PID is active only within a band around the target (25°C, configurable), and the profile clock waits outside it. Below the band the furnace heats at full power
- Below 250°C, power is capped at 50% duty cycle, for both the PID and full power. Both values are configurable
- A stopped profile keeps its place, including through Manual, Off, or a restart, until another program is loaded
- No Arduino SDK
- The shared library is checked against MISRA C++:2023, with C++23 allowed

## Current state

The C++ tests build and all 81 pass, but 22 new tests that reproduce the bugs below all fail. The simulator, frontend, and ESP32 app have not been built: this container lacks OpenSSL and zlib headers, clang, and Node.

| Area | State |
|---|---|
| Mode/state transitions | Works in part, with bugs; to be replaced (Phase 1) |
| Event queue | Can crash when full, and is read without its lock; to be replaced (Phase 1) |
| Profile execution | Missing: `UpdateNextProfileTempTarget()` always returns `ERROR`, and nothing posts `EvtTick` |
| Manual heating | Cannot work: nothing outside the tests posts `EvtManualSetOn` |
| Safety monitoring | Missing |
| Programs, preferences, logs, history | Handlers return placeholders or "not implemented" (done since, in Phase 3) |
| Simulator | Serves the UI, but heating tops out near 70°C and programs can't be listed |
| Frontend | UI mostly done; reports failed requests as successes |
| ESP32 app | Does not build: a logging demo that refers to missing files |

## Rules that apply to all phases

From `.claude/rules/` and `CLAUDE.md`:

- C++23, `.hpp`/`.cpp`, braces on their own line, `my` members, `a`/`an`/`some` parameters, `Priv` prefix on non-public methods
- Memory and type safety come before performance; members are ordered for packing
- All new code gets tests where possible. Control, safety, storage, and parsing logic therefore goes in `firmware/lib/HeatTreatFurnace` behind interfaces, leaving ESP32 drivers thin
- ESP32-only code goes in `firmware/esp32/components/`
- Code that can only be checked on hardware is listed under Verification
- No Arduino SDK, including Arduino as an ESP-IDF component and libraries that depend on it
- Library code follows MISRA C++:2023, with deviations recorded in `firmware/docs/misra-deviations.md`
- Comments only where they help readability; `bak/` is never used

## Phase A: Architecture decisions (first)

- [x] Draft the control architecture, mode and state table, and hardware safety design
- [x] **You:** edit the transition table in [control-architecture.md](firmware/docs/control-architecture.md), section 2: which state changes to which, on what command
- [x] **You:** confirm the points under "Behaviour" there
- [ ] **You:** check the contactor and SSR against "Check on your parts", section 3
- [x] Mark the document as agreed (2026-12-27)

**Done when:** every state and command pair has an agreed result.

## Phase 0: Build and test baseline

- [x] Pin the dev container to ESP-IDF v5.5.7
- [x] Convert Cursor rules to `.claude/rules/`
- [x] Add clang, Node, `flatc` 23.5.26, `libssl-dev`, `zlib1g-dev`, and CodeQL to `.devcontainer/Dockerfile`; keep one dev container definition instead of three copies
- [x] Root `CMakeLists.txt`: replace the `IDF_PATH` check, which disables host builds inside the container, with an explicit option
- [x] Remove `/home/chris/...` paths from `CMakePresets.json` and `.vscode/`
- [x] Align the frontend `flatbuffers` package (24.12.23) with the C++ version (23.5.26)
- [x] Build and run the existing C++ tests: 81 of 81 pass
- [x] Write CI for host tests, simulator build, frontend typecheck/build, clang-tidy, and MISRA; add the ESP32 build in Phase 5
- [ ] Confirm CI passes on GitHub after the first push
- [x] Add an MIT licence
- [x] Remove the PIDKiln files, which are GPL-2.0, and rewrite `config.conf`
- [x] User rebuilds and reloads the container, after the tools above are added

**MISRA C++:2023** on `firmware/lib/HeatTreatFurnace`, excluding generated and third-party code:

- [x] Try GitHub's CodeQL coding standards queries. They run on this code in C++23 mode
- [x] Coverage: queries exist for 175 rules, so paid tools aren't needed for now
- [x] Add strict warnings and `clang-tidy`; CI fails on violations
- [x] Record deviations in `firmware/docs/misra-deviations.md`, starting with Rule 4.1.1 (requires C++17; this project allows C++23)
- [x] Fix all 286 findings in our code and remove the baseline, so CI fails on any finding
- [x] Rule 8.7.1 (pointer arithmetic): the CodeQL query can't be used at any speed. It never finishes if any code, including ETL, fmt, or FlatBuffers headers, adds to a pointer in a loop. `clang-tidy` bans pointer arithmetic in our code instead

The rules were written for C++17, so newer features need manual review. The library can be described as "checked with deviations", not "compliant".

**Done when:** a fresh container builds and tests everything except the ESP32 app.

## Phase 1: Control core

Build the new core beside the old one, move the simulator to it, then delete the old state classes.

**Status:** done, except for the two power settings in preferences, which need Phase 3's settings storage.

**Modes and commands**

- [x] `ModeController`, driven by the agreed table. One table decides both what is accepted and what the snapshot lists as allowed
- [x] Every command gets a reply: accepted, or refused with a reason. A refused command never disturbs a run
- [x] Keep a stopped profile's place through Manual and Off
- [x] Loading a program replaces the previous one, and switches to Profile: Ready from Off or Manual: Idle
- [x] A finished profile ends as COMPLETED. It currently ends as STOPPED; git history suggests that was left over from before the completed state existed

**Profile execution**

- [x] `ProfileRunner`: ramp, dwell, segment advance, and completion, with position tracked in milliseconds
- [x] The first ramp starts at the current kiln temperature (`bdd/program-control.feature`)
- [x] The profile clock waits while the kiln is outside the temperature band (`PID_Temp_Threshold`)
- [x] Reject targets the kiln can't cool to, below room temperature
- [x] Start at segment is 1-based, and minute counts from program start, as `API.md` specifies. If both are given, segment wins
- [x] Reject segment numbers past the end; one past the end is currently accepted and then read

**Manual mode**

- [x] Set applies the temperature and starts heating, then holds until turned off

**Heater and PID**

- [x] Pass real elapsed time to the PID instead of a fixed 1000 ms
- [x] Outside the temperature band the PID is inactive with its integral at zero: 0% above the band, full power below it
- [x] Low-temperature power limit: cap the output at 50% while the kiln is below 250°C, both configurable. Use it as the PID's output limit, with no integral build-up against it
- [ ] Add both settings to preferences, the UI, and `API.md`
- [x] Fix the integral limit: with default gains it contributes at most 10% output, too little to hold high temperatures
- [x] Add time-proportional SSR output (`PID_Window`) behind a switch interface

**Control loop, memory, and threading**

- [x] `ControlLoop` runs the cycle; `OutputGate` is the only code that sets outputs
- [x] Small fixed command queue, one slot for a waiting profile, and a published snapshot. Nothing else is shared between tasks
  - *Why not keep profiles in the queue:* each of the 48 slots must fit the largest event, which contains a whole 2,008-byte profile. Even a tick takes 2,032 bytes, about 98 KB in total (measured on x86-64), too much for ESP32 RAM

**Switch over**

- [x] Tests for every state and command in the table, reusing the reproduction tests that still apply
- [x] Randomised test: heat is never on without a target, or with a fault present
- [x] Run tests with the address, undefined-behaviour, and thread sanitizers
- [x] Move `FurnaceMessageHandler` and the protocol to the new states, commands, and replies
- [x] Move the simulator to the new core, with simulated current, contactors, and ON/OFF buttons. Show the new states in the UI
- [x] Delete the ETL state classes, `EventQueueManager`, the events, and their tests. Don't carry over tests that miss what they claim, such as the start test that never sends Start

**Done when:** a multi-segment profile runs from load to COMPLETED in a unit test, including stop and resume, and the old state machine is gone.

## Phase 2: Safety

- [x] Add fault injection to the simulator, with a menu in the UI: sensor faults, overheated case, SSR stuck on, K1 or K2 stuck closed, failed element, and a displaced thermocouple. Moved here from Phase 4 so each check can be tried as it's built
- [x] `SafetyMonitor` in the library, evaluated every control cycle, with no knowledge of modes
- [x] Temperature trips: kiln over 1200°C, case over its configurable limit (70°C by default), configurable under-temperature, repeated configurable number of sensor faults within configurable time, stale reading with a configurable time defining stale, and heating with no temperature rise, configurable timeout
- [x] Current trips: current while commanded to 0% (SSR stuck on), and low or no current while commanded on (failed element or open circuit)
- [x] **Power self-test**, as the table in `control-architecture.md`: proves the SSR and K1 each block current, and that the current sensor works, before any heating
  - [x] Runs on profile start, resume, and engaging a manual hold; heating is impossible until it passes
  - [x] Order: SSR on with K1 open (no current), SSR off, K1 closed (no current), SSR on (normal current), then normal control
  - [x] Closes K1 exactly once and leaves it closed for heating
  - [x] Allow for slow contactors and inductive decay: current and feedback get a configurable settling time, 250 ms by default, before a step fails
  - [x] Never switches K1 while the SSR is on
  - [x] Tests: SSR stuck on, K1 stuck closed, K1 stuck open, dead sensor, failed element, and cancelling at each step, current that decays just inside and just outside the settling time, and exactly one K1 closure per start
- [x] **SSR checks while heating:** when it's commanded on, current must appear; when it's commanded off, current must stop. Skip pulses shorter than the time the check takes
  - [x] Trip after a configurable number of failed checks in a row, 3 by default. Count on and off checks separately, and repeat the check every `PID_Window` while the current stays wrong
  - [x] Tests: one or two failures then a pass don't trip; an SSR stuck on trips even though its on checks pass; an SSR stuck on at a steady 0% trips
- [x] **Current sensor calibration:** measure the zero offset in self-test step 1; find the factor from a clamp meter reading the user enters while heating; save both. Mark amps and kWh as uncalibrated until then
- [x] Contactor trips: K1 not following its command, K2 still closed after a trip or at boot, or current while K1 is commanded open
- [x] K2 opening without a fault during a run acts as Stop
- [x] Any trip, including during the self-test, opens both contactors and the SSR in the same cycle, latches, and goes to Fault
- [x] Reject setpoints and profile targets outside the configured limits
- [x] The furnace boots to Off, or to Fault if one is saved, and never resumes heating after a reset
- [x] Only Clear Fault clears a fault. It's refused while the cause persists, goes to Off, and never resumes heating
- [x] Every fault has a fixed code and a message, as listed in `control-architecture.md`
- [ ] Save the fault to flash with its code, message, time, and readings; it still blocks heating after a reboot. Switch the outputs off before writing
  - [x] Library code and tests, with the simulator saving to a file (`--state-file`)
  - [ ] ESP32 flash storage, in Phase 5
- [x] Correct the maximum to 1200°C wherever `API.md` and `frontend/PLAN_SPA.md` differ (`frontend/config.conf` is done)

**ACCEPTED:** the no-rise check is on by default, at a configurable 15 minutes for +5°C. Shorten it after a measured heating test, since the current sensor confirms the elements have power.
**ACCEPTED:** maximum temperature. Default: 1200°C from `config.conf`. Set this to your furnace and thermocouple rating. 1200 is the limit
**Note:** the case limit uses the second thermocouple.

**Done when:** each trip has a test proving the outputs go off.

## Phase 3: Storage and protocol

- [x] One file interface, `IFileStore`, with programs, preferences, logs, history, and recovery built on it in the library. The ESP32 only needs to implement the interface; the tests use an in-memory version that can fill up or fail
- [x] `FurnaceApp` holds everything around the control loop, so the simulator and ESP32 share it
- [x] One program parser and validator in the library, shared by simulator and ESP32
- [x] One time format. Determined: the API is right. `{hours, minutes, seconds}` is in the first commit, `API.md`, `frontend/programs/`, and the editor; integer seconds arrived later with the C++ simulator. Convert the simulator and its three programs
- [x] Send the program's file name as `program_name`. The simulator sends the display name, which the chart can't use to fetch the program
- [x] Implement program list and get in `FurnaceMessageHandler`. Done before Phase 2, so profiles can be run from the browser
- [x] Implement program save and delete, preferences, history, logs, and debug info
- [x] Return failure when a command is rejected or the queue is full. Commands are currently acknowledged regardless
- [x] Protocol additions: Clear Fault and Calibrate Current commands, self-test state and result, waiting-for-temperature flag, allowed commands, fault code and message, position of both contactors, and element current
- [x] Validate file names against path traversal
- [x] Handle responses larger than the 4,096-byte buffer: programs can be 10 KB, history is sent in pages, and logs in parts
- [x] Never send stored passwords to the browser; a blank field on save means unchanged
- [x] Write a CSV log for each run, with a file limit. Include average current per row and a running kWh total, added up every control cycle
- [x] Show the total kWh when a run ends

**ACCEPTED:** history on the device. `ARCHITECTURE.md` says 24 hours at 10-second intervals (8,640 points), heavy without PSRAM. Default: 24 hours at 30 seconds on ESP32, 10 seconds in the simulator.

- [x] Keep history in RAM, including current and power (about 46 KB for 24 hours at 16 bytes a point), and save it to flash in batches every 5 minutes. Flash writes pause both cores, so avoid frequent small ones; batch run logs too
- [x] Save the loaded program and its place, as "Recovery after a restart" in `control-architecture.md`: every minute while running (configurable), and on Stop, a fault, a mode change, or completion. Restore them at boot without heating
  - [x] Tests: resume after a restart in a ramp and in a dwell, a power cut during a save, a damaged save, and a program edited or deleted since it was loaded
- [x] Save current, power, and energy in each run's log. Keep the running kWh total with the place, so it survives a restart
- [x] Delete the oldest logs to keep at least a quarter of the storage free
- [x] Connect the safety settings to preferences. They apply without a restart, but can't change while heating or checking. A test checks that `config.conf` lists every preference with the same default as the firmware
- [x] **DECIDED:** the minimum kiln temperature is -10°C
- [x] Fix the SSR modulator: PID output that kept touching 0% restarted its window, so the SSR switched several times a second and gave more heat than asked for

**Done when:** every message in `proto/furnace.fbs` has a handler test.

## Phase 4: Simulator and frontend, end to end

**Simulator**

- [x] Run the real `ControlLoop`; reduce `ThermalSimulator` to a model of the furnace
- [x] Fix the heat-loss model, which limits the furnace to about 50°C above ambient
- [x] Use small control steps at high time scales
- [x] Simulate the case sensor, element current, both contactors, and the ON and OFF buttons
- [x] Implement `SetTimeScaleCommand`, currently acknowledged and ignored
- [x] Set program start, end, and current time; simulated time currently starts at 1970
- [x] Exit on Ctrl+C, saving everything first, and refuse to share a port with another copy
- [x] Add `/api/stop` and `/update-firmware` (simulated). Updates are refused outside Off; requests from other websites are refused. `/logs/:name` isn't needed: the UI downloads logs over the WebSocket

**Frontend**

- [x] `sendRequest` must reject on error responses and failed acks; it currently shows "Preferences saved!" either way
- [x] Offer only the commands the snapshot lists as allowed, and show "press ON at the furnace" while K2 is open
- [x] Show the fault code, message, and readings with a Clear Fault button, the self-test progress and result, and when a profile is waiting for temperature
- [x] Show command failures to the user, not only in the debug log
- [x] Report temperature change per hour, matching the label; the simulator sends it per second
- [x] Keep reconnecting after 30 seconds, so the UI recovers after a restart. Also treat 10 seconds of silence as a lost connection, as a power cut doesn't close it
- [x] Delete the stale generated files (pause, resume, clear-error, program-status) and the unused `multer` dependency. `npm run generate` now starts from an empty folder
- [x] Stop tracking `node_modules` (568 files)
- [x] Automate the main `bdd/` scenarios with Playwright against the simulator: `npm run e2e`, also in CI
- [x] Load the page's data once connected, and don't ask to discard changes when there are none

**Done when:** in a browser, you can create, load, run at high speed, stop, resume, and complete a program, and see an injected fault shut the heater off.

## Phase 4.5: UI design and wording review

Recommendations from looking at every page and state in a browser, at desktop and phone size. **Nothing here is built except the ticked items.** Delete or change anything you don't want.

**Already done, as you asked**

- [x] Start is disabled until ON has been pressed. In Manual, so is Set. The firmware takes this from K2's feedback contact and leaves those commands out of the allowed list
- [x] The hint above the controls says what to do next in every state, for example "Previous run interrupted at step 2 of 2. Press ON at the furnace, then press Start to resume."

**First step, on hold until the user says the plan is ready**

- [ ] **DECIDED: rename "program" to "profile" everywhere:** screen text, code, message format, the `programs/` folder, docs, and tests. "Clear" becomes "Unload Profile", and the chart's `ProgramProfile` becomes `ProfileCurve`. "Program" stays where it means software. Do it in its own commit before the wording changes. The tables below still say "program" until then

**A. Could mislead someone: fix first**

- [ ] **Old readings look live when the connection is lost.** The header shows N/A, but the dashboard cards keep the last temperatures and status, and the control buttons stay lit. Grey the cards, show "Last reading 14:32", and disable every control except Connect
- [ ] **A fault hides the lost connection.** The fault panel covers the "connection lost" message, with Clear Fault still lit. Show connection problems in a banner across the top of every page, separate from the chart
- [ ] **A fault is only explained on the Dashboard.** On other pages there's just a small red badge. Use the same banner for faults, with the message and Clear Fault
- [ ] **A program preview leaves out the first ramp.** It draws the line starting at the first target, so hardening.json appears to start at 800°C. Start it from the kiln's current temperature, as the dashboard does
- [ ] **Disabled buttons look usable.** Start stays green when disabled, and small buttons such as Calibrate and Clear Fault don't change at all. Make every disabled button plain grey
- [ ] **On a phone it can't be operated.** The page is wider than the screen, temperatures are hidden from the header, menu items lose their icons as well as their names, and the controls overlap the content. See D

**B. Layout, most useful first**

- [ ] **Put the hint, Start, and Stop together at the top of the Dashboard,** with the state in large type. The hint is the most useful text on the page, but it's small, grey, and squeezed against the mode box in the corner
- [ ] **Show only the controls for the current mode:** program choice, Start, and Clear in Profile; temperature and Set in Manual. At present all of them always show, and half are disabled
- [ ] **Replace the mode list and Set Mode button with three buttons:** Off, Profile, Manual. The current one is highlighted. One click instead of three, and the list can no longer show a mode the furnace isn't in. In a fault the list goes blank
- [ ] **Keep Stop visible on every page,** always enabled, in the same place
- [ ] **Make kiln and target temperature the largest thing on the Dashboard.** Now all 14 values have the same weight
- [ ] **Add progress for a run:** segment, ramp or dwell, time left in the segment, and finish time. Mark the finish time as moving while the program waits for the kiln
- [ ] **Move calibration to Preferences.** It's done once, but takes up space on the Dashboard
- [ ] **Move the simulator controls to their own strip** below the header. They squeeze the header and push the status off the edge of the screen
- [ ] **Move Connect and Disconnect out of the main controls,** into the connection indicator. It reconnects by itself, so they're rarely needed
- [ ] Fix overlaps: Set Mode runs over the page content, long program names spill out of their card, and the preview's legend covers the next row
- [ ] Editor line numbers run across the page instead of down it

**C. Wording**

Rules: say what happened, then what to do. Name the button exactly as it's labelled. Say "at the furnace" for physical buttons. Use one name for each thing.

| Where | Now | Recommended |
|---|---|---|
| Case temperature | "Housing" on the card, "Case" on the chart | "Case" everywhere |
| Room temperature | "Env", "Environment" | "Room" |
| Header target | "→" | "Target" |
| Manual status | MANUAL: OFF / ON | MANUAL: READY / HOLDING |
| Self-test status | CHECKING | SELF-TEST |
| Unload button | "Clear", close to "Clear Fault" | "Unload Profile" |
| Manual temperature button | "Set" | "Hold Temperature" |
| Program list | "Load program..." | "Choose a program..." |
| Finish time | "ETA" | "Finishes" |
| Program names | "hardening.json", size in bytes | "hardening", total time, and highest temperature |
| Programs page | "Manage firing programs" | "Heat treatment programs" |
| Any command while offline | "Not connected" | "Not connected to the furnace. Wait for it to reconnect, or press Connect." |
| Load with nothing chosen | nothing visible; only in the debug log | "Choose a program first." |
| Set with no temperature | nothing visible; only in the debug log | "Enter a temperature first." |
| Late command | "Not available in the current state" | "That can't be done now. If the furnace is heating, press Stop first." |
| Command during a fault | "A fault is active; clear it first" | "Fix the fault, then press Clear Fault." |
| Clear Fault refused | "The cause of the fault is still present" | "The fault is still there. Fix it, then press Clear Fault again." |
| Program refused | "The program is empty or has a target outside the limits" | "This program has a target outside your temperature limits. Edit it, or change the limits in Preferences." |
| Temperature refused | "The temperature is outside the limits" | "Enter a temperature between 20°C and 1200°C." using the real limits |
| Update refused | "Set the mode to Off before updating the firmware" | "Set the mode to Off, then press Upload Firmware again." |
| Delete a program | "Delete program "x"?" | "Delete "x"? This can't be undone." |
| Lost connection | "Waiting for reconnection..." | "Reconnecting by itself. The furnace keeps running its program." After Disconnect: "Press Connect to reconnect." |

- [ ] **Say what to check for each fault,** and move the readings to a smaller second line. For example:
  - *Now:* "301 SSR stuck on: current while commanded off (power self-test step 3, kiln 206.7 °C, case 25.6 °C, 30.0 A)"
  - *Recommended:* "**SSR stuck on.** Current is flowing while the SSR is switched off. Isolate the furnace at its disconnect, then replace the SSR." Smaller: "Code 301, self-test step 3, kiln 206.7°C, case 25.6°C, 30.0 A"
- [ ] **Number the steps after a fault:** 1. Fix the cause. 2. Press Clear Fault. 3. Press ON at the furnace. 4. Set the mode to Profile and press Start to resume
- [ ] **Explain K1 and K2 where they appear:** "heater contactor (K1)", "main contactor (K2)"
- [ ] **Preferences: use plain names, units, and a short explanation.** The page shows names from the config file, such as `MAX31855_Error_Grace_Count`, with no units. `Thermal_Runaway` 15 is minutes, `Sensor_Stale_Time` 2000 is milliseconds, and `Low_Temp_Max_Power` 50 is a percentage. Recommended: "Minutes at full power without a rise before a fault: 15 min"
- [ ] **Preferences: use the right kind of control.** On/off switches instead of 0 and 1, lists for choices such as Wi-Fi mode, and a time zone list instead of seconds from GMT
- [ ] **Preferences: put everyday settings first,** and safety, PID, and power circuit settings under "Advanced"
- [ ] About page: describe heat treatment instead of ceramics and glass, and link to the real repository. The links are still placeholders. The first paragraph looks like PIDKiln's wording, so rewrite it for the licence too

**D. Phones and accessibility**

- [ ] Phone layout: kiln temperature, target, state, and Stop fixed at the top; the menu along the bottom with names; cards in one column
- [ ] Touch targets at least 44 pixels high. The small buttons are about 22, and Delete sits right beside Edit
- [ ] White on the red and orange buttons has a contrast of about 2.8 to 1. The usual minimum is 4.5 to 1. Use darker red and orange, or dark text
- [ ] Don't rely on colour alone: "Case" and "Env" are two similar greys on the chart
- [ ] Label every input for screen readers, and show clearly which control has the keyboard focus

**E. Smaller improvements**

- [ ] Save and error messages in the page instead of browser pop-ups
- [ ] View a run log as a chart with its energy and result. It's raw text in a pop-up, cut off at 2,000 characters
- [ ] Mark changed preferences, and keep Save visible without scrolling through all 50
- [ ] Hide empty sections on the Debug page
- [ ] Put the kiln temperature and state in the browser tab's title, for example "512°C RUNNING"

**DECIDE**

- Do A, B, C, and D now, and move E to Phase 6? *Default: yes*
- "Room" instead of "Env", and "Unload" instead of "Clear"? *Default: yes*
- Stay with dark only, or follow the device's light or dark setting? *Default: dark only*

**Done when:** you've approved the wording, every state has been checked at desktop and phone size, and the `bdd/` scenarios use the new labels.

## Phase 4.6: Hardware simulator

A second ESP32 wired to the main one. It stands in for K1, K2, the SSR, both thermocouple chips, the current transformer, the watchdog, and the furnace buttons. Its console sets conditions and shows what the main ESP32 is doing. **Paused until Phase 4.5 is done.** A first draft of its furnace model and commands is in `build/handover/FurnaceBench`. It hasn't been compiled or tested.

- [ ] Furnace model shared with the PC simulator, so both behave the same
- [ ] Console: set temperatures, break any part, press buttons, cut the power; show SSR duty, contactors, watchdog pulses, and sensor reads
- [ ] Pretend to be two MAX31855 chips on one bus. Check first that an ESP32 releases the shared data line while it isn't selected; if not, each needs a buffer chip
- [ ] A 60 Hz signal for the current sensor input. Needs the current transformer's rating, burden resistor, and bias voltage
- [ ] Warn when K1 moves while the SSR is on
- [ ] Wiring guide, keeping GPIO 12 to 15 free on the main ESP32 for JTAG. Stopping in a debugger also stops the watchdog pulses, so the simulated watchdog can be switched off
- [ ] Unit tests on the PC, and a build in CI

## Phase 5: ESP32 application

- [ ] Replace the demo in `firmware/esp32/main`; fix its CMake files, which name a missing `Log.cpp` and `../components`
- [ ] Make the library build as an ESP-IDF component as well as on the host
- [ ] Update `LogBackend` to the current logging interface; drop spdlog
  - *Why:* `firmware/esp32/main/LogBackend.*` passes logs to the ESP32's logger, but was written for an older version of the library's class and no longer compiles. spdlog is a second logging library used only by the demo; `LogService` already does the job
- [x] Fix the library's `LogBackend::ShouldLog`, which was inverted: it rejected the messages its comment says to keep
- [ ] Partition table with two app slots for updates plus storage; add `sdkconfig.defaults`
- [ ] Evaluate https://github.com/digiexchris/esp-max318-thermocouple for bugs and suggest fixes to be submitted upstream. Check that it doesn't depend on Arduino, and that it supports two sensors on one bus
  - *Found so far:* no Arduino dependency outside its Arduino example. `read()` checks the chip temperature limits before it has read the chip temperature, so that check uses the previous value. A dead chip that sends all zeros reads as a valid 0°C
- [ ] Components: MAX31855 over SPI using https://github.com/digiexchris/esp-max318-thermocouple, SSR, K1, and K2 trip relay outputs (energised while there's no fault), feedback from both contactors, current sensor on ADC1, watchdog pulse, storage, Wi-Fi, HTTP/WebSocket transport, time sync
- [ ] Implement `IFileStore` on LittleFS. Everything saved goes through it: programs, preferences, logs, history, faults, calibration, and run recovery. `Write` must replace a file completely or not at all, by writing a temporary file and renaming it
- [ ] Create `FurnaceApp` with a history buffer of 2,880 points at 30-second intervals, and call its `Flush` before a planned restart
- [ ] Outputs are set to off first thing at boot
- [ ] Control task alone on core 1 at high priority; Wi-Fi, web server, files, and logs on core 0. Network loss never affects control
- [ ] Start pulsing the external watchdog well within its 8 s timeout after boot, and show in the UI when its latch has tripped
- [ ] Keep the K2 trip relay off at boot until the first control cycle finds no fault
- [ ] Internal task watchdog watches the control task and reboots on timeout. The ESP-IDF default only prints a warning
- [ ] The control task pulses the external watchdog (TPS3431, 100 nF for about 8 s) after each good cycle, never through PWM
- [ ] Wi-Fi station mode with access-point fallback for first setup
- [ ] Serve gzipped frontend files from flash
- [ ] Firmware update with rollback, refused unless the furnace is OFF
- [ ] HTTP endpoints as in `API.md`: use `GetUpdateRefusal`, tell the browser the update succeeded before rebooting, and refuse requests from other websites, including WebSocket connections
- [ ] Require login for control, preferences, and firmware update; no shipped default password

**ACCEPTED:** pins, set in Kconfig. These are placeholders to confirm before wiring:

| Signal | GPIO |
|---|---|
| MAX31855 SCK / MISO | 18 / 19 |
| Kiln CS / case CS | 5 / 17 |
| SSR | 25 |
| Heater contactor K1 | 26 |
| Fault trip for K2 | 32 |
| Watchdog pulse | 27 |
| K1 / K2 feedback (isolated, high = closed, external pull-downs) | 34 / 39 |
| Element current (ADC1) | 35 |
| Watchdog latch tripped | 36 |

**ACCEPTED:** 4 MB flash and no PSRAM assumed.
**LITTLEFS:** use LittleFS instead of the documented SPIFFS. It handles power loss better but adds a dependency.

**Done when:** the firmware builds in CI, boots to OFF, and passes the bench checks below.

## Phase 6: UI roadmap (`frontend/PLAN_SPA.md`)

- [ ] Go to the dashboard after loading a program
- [ ] Start from a chosen segment or minute
- [ ] Visual program editor
- [ ] Configurable state broadcast interval
- [ ] Configurable backend URL, with an allowed-origins setting on the device
- [ ] Element current as a line on the chart. The dashboard, history, and logs already have it
- [ ] Estimated power on the dashboard. Energy per run is done
- [ ] Event markers on the chart (start, stop, segment). The run logs have these events; the history doesn't
- [ ] Mobile layout, loading states, notifications, accessibility

## Phase 7: Documentation

- [ ] Replace `StateTransitionTable.md` with a link to `control-architecture.md`
- [ ] Update `API.md` (HTTP sections), `ARCHITECTURE.md`, and `DEVELOPMENT.md`, which still describe the old design and the Node simulator. The WebSocket messages in `API.md` are done
- [x] Delete the documents about the deleted state machine: `firmware/docs/fsm-gap-analysis*.md`, `mode-centric-refactor-plan.md`, `simulator-plan.md`, and `firmware/lib/HeatTreatFurnace/Pid/PLAN.md`
- [ ] Update `firmware/README.md` for v5.5.7 and the real layout
- [x] Correct the simulator description in `CLAUDE.md`
- [ ] Correct the rest of `CLAUDE.md`: it names CppUTest (tests use doctest) and `firmware/components/` (the code is in `firmware/lib/`)
- [x] Remove `platformio.ini`, which was set up for the Arduino framework
- [ ] Hardware safety and wiring guide, from section 3 of `control-architecture.md`: power path, self-resetting case thermal switch in the K2 coil circuit, E-stop, ON/OFF buttons and latch, fused ESP32 supply from ahead of K2, watchdog chip with its latch, LED, trigger filter, and RESET button, snubbers on the K1 and K2 coils, and an independent kiln over-temperature controller
- [ ] Later: investigate drawing the schematics in KiCad, either through a KiCad MCP server or by generating the schematic files directly
- [ ] Commissioning and PID tuning guides

## Verification

**Automated:** host unit tests, simulator browser tests, frontend typecheck, and ESP32 build on every change.

**On hardware (you; I can't test these).** Do these in order, with no heating element until the last step:

1. Outputs stay off through power-up, reset, and flashing
2. Thermocouple reads correctly at room temperature and in boiling water
3. Unplugging either thermocouple trips a fault and opens both contactors
4. SSR duty cycle matches the reported percentage, using a lamp as the load
5. Halting the control task triggers the internal watchdog and leaves outputs off
6. The external watchdog drops K2 with its input held high, held low, and disconnected. The latch holds after the pulse: ON does nothing and the LED stays lit until RESET is pressed. A short press of RESET always clears the latch and restarts the ESP32. Switching K1 and K2 repeatedly doesn't trip it, and it always powers up untripped
7. K2 stays open after every trip and reset until ON is pressed, and stays closed through Stop, Off, and a change of program. K1 opens at every stop. Pressing ON never starts heating by itself
8. The case thermal switch and E-stop each drop K2 with the ESP32 unpowered or halted
9. The power self-test passes on good hardware and catches each of these when simulated: SSR bypassed, K1 bypassed, element disconnected, and current sensor disconnected. Measure K1's and the SSR's real switching times and set the settling times from them
10. The longest control-cycle delay during history saves is recorded and well below both watchdog timeouts
11. A supervised low-temperature run, then PID tuning

The software cutoff does not replace an independent hardware over-temperature cutoff. An SSR can fail closed, so fit one before unattended use.

## Order

Phase A comes first; Phase 0 can run alongside it. Phases 0 to 4.6 run in sequence, and Phase 5 follows them. Phase 6 needs Phase 4. Update documentation alongside each phase, and use Phase 7 to catch what remains.
