# Completion Plan

Edit this file freely: reorder, delete, or annotate anything. Items marked **DECIDE** have a default that will be used unless you change it.

## Context, and decisions so far

The state machine, PID, message codec, simulator shell, and frontend exist, but they don't yet add up to a furnace that can run a profile. This plan replaces the event-driven state machine with a fixed control cycle ([control-architecture.md](firmware/docs/control-architecture.md)), finishes the shared library, proves it end to end in the simulator, builds the ESP32 app on the same code, then adds the pending UI features.

Decisions made so far:

- ESP-IDF v5.5.7, pinned in the dev container Dockerfiles
- Hardware: ESP32-S3 for the main controller, and an original ESP32 as the hardware simulator; a MAX31855 or MAX31856 thermocouple chip each for the kiln and the case; two 3-phase contactors and a 3-phase SSR with their poles chained; feedback from both contactors; element current sensor; TPS3431 watchdog chip
- 240 V supply with two live conductors
- Maximum temperature 1200°C
- Manual mode holds a set temperature until the user turns it off, with no profile
- Scope: simulator, ESP32, and the `frontend/PLAN_SPA.md` roadmap
- Heater contactor (K1): closed by the firmware while a run or manual hold is active
- Main contactor (K2): switched by ON and OFF buttons at the furnace, and tripped by a fault. ON only works while the ESP32 has no fault and the watchdog hasn't tripped. A watchdog trip latches in hardware until RESET is pressed at the furnace. The ESP32 is powered from ahead of K2, so the UI survives a trip. Pressing ON is needed only after it has opened, so profiles can be stopped, swapped, and started remotely
- **Power self-test before heating:** switch the SSR and K1 in turn and measure the current, to prove that each one can cut the power. It runs at every start, resume, and manual hold, and closes K1 only once, so it adds no wear
- **SSR checked while heating:** current must appear when it switches on and stop when it switches off, within the SSR's own switching time (configurable)
- Every fault has a code and message, saved to flash with the readings at the time
- A fault goes to a Fault state, which refuses everything except Clear Fault. Clearing it goes to Off, with the program and its place kept. It survives a reboot
- The PID is active only within a band around the target (25°C, configurable), and the profile clock waits outside it. Below the band the furnace heats at full power
- Below 250°C, power is capped at 50% duty cycle, for both the PID and full power. Both values are configurable
- A stopped profile keeps its place, including through Manual, Off, or a restart, until another program is loaded
- No Arduino SDK
- The shared library and the ESP32 app are checked against MISRA C++:2023. All our C++ is C++17, the version those rules cover

## State of the project when this plan was written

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

- C++17, `.hpp`/`.cpp`, braces on their own line, `my` members, `a`/`an`/`some` parameters, `Priv` prefix on non-public methods
- Memory and type safety come before performance; members are ordered for packing
- All new code gets tests where possible. Control, safety, storage, and parsing logic therefore goes in `firmware/lib/HeatTreatFurnace` behind interfaces, leaving ESP32 drivers thin
- ESP32-only code goes in `firmware/esp32/components/`
- Code that can only be checked on hardware is listed under Verification
- No Arduino SDK, including Arduino as an ESP-IDF component and libraries that depend on it
- Library and ESP32 app code follows MISRA C++:2023 with no deviations. What the tools can't fully check is recorded in `firmware/docs/misra-deviations.md`
- Comments only where they help readability; `bak/` is never used

## Phase A: Agree the control architecture, states, and hardware safety

- [x] Draft the control architecture, mode and state table, and hardware safety design
- [x] **You:** edit the transition table in [control-architecture.md](firmware/docs/control-architecture.md), section 2: which state changes to which, on what command
- [x] **You:** confirm the points under "Behaviour" there
- [ ] **You:** check the contactor and SSR against "Check on your parts", section 3
- [x] Mark the document as agreed (2026-12-27)

**Done when:** every state and command pair has an agreed result.

## Phase 0: Get everything building, with tests, MISRA checks, and CI

- [x] Pin the dev container to ESP-IDF v5.5.7
- [x] Convert Cursor rules to `.claude/rules/`
- [x] Add clang, Node, `flatc` 23.5.26, `libssl-dev`, `zlib1g-dev`, and CodeQL to `.devcontainer/Dockerfile`; keep one dev container definition instead of three copies
- [x] Root `CMakeLists.txt`: replace the `IDF_PATH` check, which disables host builds inside the container, with an explicit option
- [x] Remove `/home/chris/...` paths from `CMakePresets.json` and `.vscode/`
- [x] Align the frontend `flatbuffers` package (24.12.23) with the C++ version (23.5.26)
- [x] Build and run the existing C++ tests: 81 of 81 pass
- [x] Write CI for host tests, simulator build, frontend typecheck/build, clang-tidy, and MISRA; add the ESP32 build in Phase 5
- [ ] Confirm CI passes on GitHub. It runs only when started by hand: Actions, CI, Run workflow
- [x] Add an MIT licence
- [x] Remove the PIDKiln files, which are GPL-2.0, and rewrite `config.conf`
- [x] User rebuilds and reloads the container, after the tools above are added

**MISRA C++:2023** on `firmware/lib/HeatTreatFurnace`, excluding generated and third-party code:

- [x] Try GitHub's CodeQL coding standards queries. They run on this code
- [x] Coverage: queries exist for 175 rules, so paid tools aren't needed for now
- [x] Add strict warnings and `clang-tidy`; CI fails on violations
- [x] Switch all our C++ from C++23 to C++17, which rule 4.1.1 requires. That was the only deviation, so none are left
- [x] Fix all 286 findings in our code and remove the baseline, so CI fails on any finding
- [x] Rule 8.7.1 (pointer arithmetic): the CodeQL query can't be used at any speed. It never finishes if any code, including ETL, fmt, or FlatBuffers headers, adds to a pointer in a loop. `clang-tidy` bans pointer arithmetic in our code instead

The library can be described as "checked against MISRA C++:2023", not "compliant", because the tools can't fully check every rule.

**Done when:** a fresh container builds and tests everything except the ESP32 app.

## Phase 1: Replace the state machine with a new control loop for modes, profiles, and the PID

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
- [x] Add both settings to preferences and the UI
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

## Phase 2: Detect faults, test the power circuit, and shut off safely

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

## Phase 3: Save programs, preferences, logs, and history, and resume after a restart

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

## Phase 4: Finish the simulator and web page, with browser tests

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

## Phase 4.5: Redesign the web page, and add the lid switch, units, start points, and SSR timing

Recommendations from looking at every page and state in a browser, at desktop and phone size. **Nothing here is built except the ticked items.** Delete or change anything you don't want.

**Already done, as you asked**

- [x] Start is disabled until ON has been pressed. In Manual, so is Set. The firmware takes this from K2's feedback contact and leaves those commands out of the allowed list
- [x] The hint above the controls says what to do next in every state, for example "Previous run interrupted at step 2 of 2. Press ON at the furnace, then press Start to resume."

**First step: one word for a profile**

- [x] **Rename "program" to "profile" everywhere:** screen text, code, message format, the `programs/` folder, docs, and tests. "Clear" becomes "Clear Profile", and the chart's `ProgramProfile` becomes `ProfileCurve`. "Program" stays where it means software. Done in its own commit

**A. Fix what could mislead someone: old readings, hidden faults, and wrong previews**

- [x] **Old readings look live when the connection is lost.** The header shows N/A, but the dashboard cards keep the last temperatures and status, and the control buttons stay lit. Grey the cards, show "Last reading 14:32", and disable every control except Connect
- [x] **A fault hides the lost connection.** The fault panel covers the "connection lost" message, with Clear Fault still lit. Show connection problems in a banner across the top of every page, separate from the chart
- [x] **A fault is only explained on the Dashboard.** On other pages there's just a small red badge. Use the same banner for faults, with the message and Clear Fault
- [x] **A profile preview leaves out the first ramp.** It draws the line starting at the first target, so hardening.json appears to start at 800°C. **DECIDED:** start it from the profile's own start temperature, 20°C if it has none
- [x] **Disabled buttons look usable.** Start stays green when disabled, and small buttons such as Calibrate and Clear Fault don't change at all. Make every disabled button plain grey
- [x] **On a phone it can't be operated.** The page is wider than the screen, temperatures are hidden from the header, menu items lose their icons as well as their names, and the controls overlap the content. See D

**B. Rearrange the Dashboard, and add the profile editor, start points, lid, and System page**

- [x] **Put the hint, Start, and Stop together at the top of the Dashboard,** with the state in large type. The hint is the most useful text on the page, but it's small, grey, and squeezed against the mode box in the corner
  - **DECIDED:** no hint during a normal run, because the progress summary already says it. Show one only when it adds something, such as waiting for the furnace to catch up
- [x] **Show only the controls for the current mode:** profile choice, Start, and Clear in Profile; temperature and Set in Manual. At present all of them always show, and half are disabled
- [x] **Replace the mode list and Set Mode button with three buttons:** Off, Profile, Manual. The current one is highlighted. One click instead of three, and the list can no longer show a mode the furnace isn't in. In a fault the list goes blank
- [x] **Keep Stop visible on every page,** always enabled, in the same place. **DECIDED: it works during a lost connection too.** The page remembers it and sends it as soon as it reconnects. Until the furnace confirms it, the page says "The furnace has NOT stopped yet", with Cancel Stop and a reminder to press OFF at the furnace to stop now. This part is built; the page must stay open
- [x] **Make kiln and target temperature the largest thing on the Dashboard.** Now all 14 values have the same weight
- [x] **DECIDED: the chart keeps showing the temperature history in every state,** including Off and Manual with nothing set. Changing mode never clears it; only the profile line goes away
- [x] **Add progress for a run:** segment, ramp or dwell, time left in the segment, and finish time. Mark the finish time as moving while the profile waits for the kiln
- [x] **DECIDED: replace the text editor with a form and a graph.** See the mockup. Both edit the same profile, so a change in one shows in the other
  - *Form:* name, description, and for each step its target, ramp time, and dwell time. Add and remove steps, and move them up and down
  - *Graph:* drag a point up or down to change its temperature, and left or right to change its time. Arrow keys do the same. The graph can't add or remove points; the form does that
  - A point stops at the neighbours on its left and right, and at the temperature limits. **The other points stay where they are,** so moving one later shortens what follows it. Only the last point can make the profile longer
  - Mistakes are shown beside the box they're in, and saving is blocked until they're fixed
- [x] **DECIDED: download and upload profiles.** Download saves the profile's file to the computer. Upload checks a file, then opens it in the editor to look over; nothing is stored until Save Profile
  - A bad file is refused with the exact problem, such as "Step 2 has a target of 1500°C. Your limits are 20 to 1200°C.", and a link to the format in the wiki
  - Refuse names it doesn't know, such as a misspelt `wait_within`. A typing mistake would otherwise go unnoticed
  - Saving under a new name makes a copy, and the original stays as it is
  - The firmware makes the final check on saving, as it does now. The page and firmware must agree: test both with the same set of good and bad files
  - [x] **Automated test of the browser's validator.** Keep one folder of good and bad profile files, each with the answer expected. The browser tests and the firmware's unit tests both run through it, so CI fails if the two ever disagree. Include missing and wrong units, limits in °C and °F, unknown names, and files too large or cut short
  - [x] **The firmware also refuses unknown names and a missing unit.** It already checks the format on every save and load, and the temperature limits on load, wherever the file came from. Test by sending bad files straight to it, skipping the page
  - **DECIDED:** a file that doesn't say which unit it's in is refused, with the line to add. Never guess: 500 could be either
  - **DECIDED:** the page checks everything in the browser before sending anything to the furnace, so mistakes show at once
  - Ask before replacing a profile with the same name
- [x] **DECIDED: the user can choose where a profile starts, at any time,** including a point it has already passed. See the mockup
  - The start point is always shown beside Start, with what it means: how far the furnace must first heat or cool, any dwell it skips, what it repeats, and how much of the profile is left
  - After Stop, it's where the run stopped, so Stop then Start simply carries on. For a newly loaded profile, it's the beginning
  - **On the chart:** a tooltip follows the mouse with the time and temperature at that point. Clicking, tapping, or right-clicking opens a small box there with Cancel and Jump to Here. Arrow keys and Enter do the same
  - **DECIDED: the box is the same in every state.** Jump to Here sets the place in the profile, forwards or back. If a run is going, it goes there at once; if not, nothing heats until Start
  - **DECIDED:** a jump takes two clicks, one to open the menu and one on Jump to Here, with no further confirmation. The menu warns if the furnace will heat at full power, and lists what is skipped or repeated. Its buttons ignore clicks for the first half second
  - **DECIDED: the menu opens with Cancel under the pointer,** above Jump to Here, and always sits the same way relative to the mouse. Near the top of the page it moves down, so the pointer is over its text. The pointer never starts on Jump
  - **Jump to Another Point** lists the same choices as buttons: where it stopped, the beginning, and where the profile reaches a temperature. That temperature starts as the furnace's own and can be edited. Every match is listed, marked "while heating" or "while cooling", because a profile with peaks passes it more than once
  - Choosing from that list opens the same box on the chart, in every state
  - It never skips ahead by itself, because it can't tell which peak the user means
  - Going to a point heats as fast as the furnace can, and the profile clock waits until it's there. The low-temperature power limit still applies. With the wait set to 0, the clock doesn't wait
  - **DECIDED: each profile has a start temperature,** set in the editor and saved as `"start_temp"` in the profile's unit. *Default: 20°C.* Step 1's ramp starts there, so the planned line never depends on the furnace, Board Temp, or the room
  - Starting at the beginning first goes to the start temperature as fast as possible: full power if colder, heat off if hotter. The profile clock waits for it. A hot furnace can take hours to cool, so the page says so before Start, and the user can jump to another point instead
  - **DECIDED:** a "?" beside the start temperature in the editor says "This value should be greater than your highest room temperature, or there is a chance the furnace will not turn on, because it will not be able to cool to that temperature." The furnace can begin once it's within the wait setting of the start temperature, so with the defaults (20°C, wait 25°C) that means a room up to 45°C
  - *Firmware (built):* one Jump command sets the place in Ready, Stopped, Completed, and Running, in seconds, not whole minutes. While Running it needs no new self-test and doesn't cycle K1. The furnace keeps the place, so every browser shows the same one and it survives a restart. Start then needs no position of its own
  - *Firmware bug, fixed:* part way into step 1, the ramp was worked out as if it had begun at the furnace's current temperature, so the target jumped too high. It now comes from the profile's start temperature
  - The run log records each jump. Test jumps both ways, into a dwell, across a dwell, and to a point far hotter and far colder than the furnace
- [x] **DECIDED: show "MAIN POWER IS OFF" beside the state** in the large temperature row, on every page, whenever K2 is open. Not while the connection is lost, when it isn't known
  - Start and Hold Temperature are disabled then. Hovering, tapping, or moving the keyboard to them shows "The main power is off. Turn on the main contactor: press ON at the furnace."
- [x] **DECIDED: pause while the lid is open, and carry on when it closes.** The rules are under "Lid switch" in [control-architecture.md](firmware/docs/control-architecture.md). They cover profiles and manual holds
  - **DECIDED:** a lid panel beside Stop on every page: green with "Lid closed", orange with "Lid open", each with its own icon, so it doesn't rely on colour. Grey with "Lid unknown" while the connection is lost
  - While a run or manual hold is paused, the state beside the temperature changes to "Paused" with a pause icon. The hint says "Paused because the lid is open. Heating starts again by itself when the lid closes. If it stays open, the run stops in 12 min.", counting down
  - Start and Hold Temperature are disabled while it's open, with "The lid is open. Close it first." Stop, Off, and Jump still work
  - *Built:* the lid in the firmware library, message format, simulator controls, and run log, and the Paused state and hints on the page. The lid panel and the lid in the history are built too; the chart's tooltip shows it. Tested: open and close in every state, during the self-test, and in the middle of a dwell; Stop while paused; a restart while paused; a switch that chatters
  - **DECIDED:** a "Lid switch fitted" preference, on by default, for equipment without one. Like every preference that affects control, it can't be changed while heating, testing, or paused. *Built* (`Lid_Switch_Fitted`); its plain name comes with section C
  - **DECIDED: after 15 minutes open, the run ends as if Stop had been pressed:** Stopped for a profile, Ready for a manual hold. K1 and the SSR are already off from the moment the lid opened; this only cancels the automatic restart. "Minutes the lid can stay open during a run" in Preferences, from 1 to 120 (`Lid_Open_Limit`). It can't be disabled, or closing the lid days later could start heating. The hint then says why it stopped and how to carry on
- [x] **DECIDED: change the dashboard chart and cards**
  - *Built:* all the cards, and both charts
  - Case temperature gets its own scale on the right, up to double its highest reading, rounded up to an even number. It has a dotted line, so it doesn't rely on colour
  - **DECIDED:** no names beside the lines. A legend under the chart shows each line's colour and style, and each scale has a title: "Furnace °C" on the left, "Case °C" on the right. The run log chart does the same. The case entry just says "Case"; the title on the right shows which scale it uses
  - *Chart, built:* everything below for the dashboard. The run log chart is in section E
    - It opens on the whole profile, or the last hour without one. Reset Zoom goes back to that
    - It holds at least 24 hours however long the page stays open. Before, live readings pushed the history out in little over an hour
    - The part of a profile before the start point is drawn leading up to now, so it can still be clicked
  - A thin strip under the temperatures shows average heating power. The SSR switches every few seconds, so on a chart hours long its pulses would merge into a solid block
  - **DECIDED:** the strip follows the PID. Each point is the average power since the one before, which the history already records every 30 seconds, so the page only needs to draw it
  - **DECIDED: cards** are Power, Case, Profile Time ("1 h 5 min of 3 h 25 min"), Run Time, Energy, and Last Run. In Manual: Power, Case, Time Held, and Energy. Element current, Board Temp, and K2 move to the System page
  - **Run Time** is real time since the first Start, so it's longer than Profile Time when the profile waits. The line underneath says how much: "12 min of it catching up"
  - **DECIDED: show where the furnace was catching up.** That part of the furnace's line is solid purple, over a shaded band, with "Catching Up To Profile" in the legend. The run log chart does the same, and lists each one with the time it added
    - The chart runs in real time, so the planned line is stretched where the profile waited, and the rest moves later
    - *Firmware:* history and run logs must record the place in the profile and whether it was waiting at each point. The page can't work it out reliably from temperatures. *Built,* for the dashboard chart. The run log has the `place_s` and `waiting` columns, ready for its own chart in section E
    - Only waiting for the furnace counts, not an open lid. Show the band when the profile clock is waiting, so with the wait turned off there's never one
  - **Power** is one moment: the present duty and what it works out to, such as "72%, 5.1 kW"
  - **Energy** says what it covers, in its title and a line underneath:
    - "Energy, This Profile": from the run's first Start until it completes or is cleared, across stops, lid pauses, and restarts. Time in Manual isn't counted. The line underneath reads "hardening, since 12:40"
    - "Energy, This Hold": from pressing Hold Temperature until it stops. A new hold starts again from zero
    - The two are never added together, whatever order they're used in. Each has its own run log. The firmware already counts them separately
    - Leave out "since" while the time isn't known
  - **DECIDED: show the time and energy of the last run of each profile,** on the Profiles page and in the Last Run card: "3 h 40 min, 14.8 kWh", or "Not run yet". The time is real time, including catching up. Just the last run, not an average. This replaces estimating energy before a run
    - **DECIDED:** a run stopped before the end counts too, because that's a normal way to use a profile
    - **DECIDED:** a run is over when it completes, the profile is cleared, another is loaded, it's started again from near the beginning (the first 20% of the profile), or it has been stopped for an hour. There's no minimum length
    - After that hour, the place is kept, and Start from there begins a new run. The hour starts again if the furnace restarts
    - **DECIDED:** time in Manual never counts towards a profile's run, before it or after it. A hold can't be linked to a profile: there may be several in a row, or no profile at all
    - Save the figures separately from the profile and its logs, so they aren't in downloads and survive deleting a log. Saving changes to a profile keeps them, marked "before the last edit". Deleting the profile deletes them
    - Without a line voltage or a calibrated current sensor, show the time alone
  - **DECIDED:** moving around the profile keeps the same run, its log, and its totals, both while running and after Stop
- [x] **DECIDED: a System page, replacing Debug.** Wi-Fi, IP address, clock source, watchdog, and memory appear once the ESP32 reports them, in Phase 5
  - Status, each with an icon and words: K1, K2, SSR, lid, both thermocouples, current sensor, watchdog, last fault, Wi-Fi, IP address, clock source, firmware version, time since startup, and free storage and memory
  - Graphs: element current as on and off pulses over the last minute, temperature over the last hour, energy used per minute, and Board Temp
  - Firmware update and the message log stay here, as tools
  - **Firmware version:** built, except in the ESP32 app. Set once, at build time, from the git tag and commit, and use it in the library, simulator, and ESP32 app. Show it here and on the About page, write it in each run log, and show the old and new versions after an update
  - *Firmware:* the page gets a status message every 0.5 s, too slow to draw short pulses. Report the SSR's on time and its current while on for each `PID_Window` instead, or each second if that's longer
- [x] **DECIDED: "Element Current", on the System page, shows the last reading taken while the SSR was on,** for as long as a profile or manual hold is running, even while the power is at 0%. The page shows the instant reading now, so it would flicker between about 30 A and 0 as the SSR switches
  - When nothing is running, show the sensor's own reading. That's 0 A, unless current is flowing when it shouldn't, such as fault 301. Don't hide that behind a fixed zero
  - **DECIDED:** show ageing beside the calibration in Preferences, for example "3% lower than when calibrated"
- [x] **Move calibration to Preferences.** It's done once, but takes up space on the Dashboard
- [x] **Move the simulator controls to their own strip** below the header. They squeeze the header and push the status off the edge of the screen
- [x] **Move Connect and Disconnect out of the main controls,** into the connection indicator. It reconnects by itself, so they're rarely needed
- [x] **DECIDED: the furnace's name or IP address can be entered in the connection indicator,** and is saved in that browser. Without one, the page connects to the furnace it came from
  - Changing it clears the old furnace's readings and chart, and is refused while a Stop is waiting to be sent, so the Stop can't reach the wrong furnace
  - Firmware can only be updated from the furnace's own page
- [x] Fix overlaps: Set Mode runs over the page content, long profile names spill out of their card. The preview's legend covering the next row is fixed

**C. Reword messages, and add equipment type, units, and plain preferences**

The table is done, including the notes beside it.

Rules: say what happened, then what to do. Name the button exactly as it's labelled. Say "at the furnace" for physical buttons. Use one name for each thing.

| Where | Now | Recommended |
|---|---|---|
| Case temperature | "Housing" on the card, "Case" on the chart | "Case" everywhere |
| Circuit board temperature | "Env", "Environment" | "Board Temp" |
| Header target | "→" | "Target" |
| Manual status | MANUAL: OFF / ON | MANUAL: READY / HOLDING |
| Self-test status | CHECKING | SELF-TEST |
| Unload button | "Clear", close to "Clear Fault" | "Clear Profile" |
| Manual temperature button | "Set" | "Hold Temperature" |
| Profile list | "Load profile..." | "Load Profile" |
| Finish time | "ETA" | "Finishes" |
| Profile names | "hardening.json", size in bytes | "hardening", total time, and highest temperature |
| Profiles page | "Manage firing profiles" | "Manage Profile" |
| Any command while offline | "Not connected" | "Not connected to the furnace. Wait for it to reconnect, or press Connect." |
| Load with nothing chosen | nothing visible; only in the debug log | "Choose a profile first." |
| Set with no temperature | nothing visible; only in the debug log | "Enter a temperature first." |
| Late command | "Not available in the current state" | "That can't be done now. If the furnace is heating, press Stop first." | <- this can be made smarter, the furnace knows if it's in a heating state.
| Command during a fault | "A fault is active; clear it first" | "Fix the fault, then press Clear Fault." |
| Clear Fault refused | "The cause of the fault is still present" | "The fault is still there. Fix it, then press Clear Fault again." | <- make this smarter. eg, if the thermocouple is reporting a fault, "Thermocouple fault: Case thermocouple open circuit. Press Clear Fault once fixed."
| Profile refused | "The profile is empty or has a target outside the limits" | "This profile has a target outside your temperature limits. Edit it, or change the limits in Preferences." | <- make this smarter too. if it's empty, say so. if it's outside the limits, say so. if there's a different kind of problem, say so.
| Temperature refused | "The temperature is outside the limits" | "Enter a temperature between 20°C and 1200°C." using the real limits |
| Update refused | "Set the mode to Off before updating the firmware" | "Set the mode to Off, then press Upload Firmware again." |
| Delete a profile | "Delete profile "x"?" | "Delete "x"? This can't be undone." |
| Lost connection | "Waiting for reconnection..." | "Reconnecting by itself. The furnace keeps running its profile." After Disconnect: "Press Connect to reconnect." | <- more like "Reconnecting web interface" after disconnect "Press connect to connect to furnace.

- [x] **DECIDED: let the user choose what the equipment is called.** New preference "Equipment type": Furnace, Kiln, or Oven. *Default: Furnace*
  - The page uses the chosen word everywhere it now says "furnace" or "kiln": the logo and tab title, "Press ON at the oven", the temperature label on the header, dashboard, and chart, hints, faults, and refusals. At present it mixes the two: "Kiln" for the temperature and "furnace" for the equipment
  - It only changes words. Limits, tuning, and safety checks stay the same
  - **DECIDED: no exceptions on screen.** Wherever the user would see "Furnace", show their equipment type. That includes chart legends, scale titles, and tooltips ("Oven °C"), the lid, main power, start point, and catching up messages, upload and preference errors, every "?" explanation, System page labels, update messages, and the simulator's buttons. The About page and wiki name all three, because they're fixed text
  - Keep the word in one place in the page and one in the firmware, and build every message from it. *Test:* open every page and state with each choice, and fail if either of the other two words appears anywhere, including tooltips, screen reader labels, and firmware messages. Names the user typed, such as a profile called "kiln test", don't count. Leave the About page and the Equipment type list out of the test
  - Some messages come from the firmware, such as "Kiln thermocouple fault", so they have to follow the setting too
  - Names in code, saved files, and run log columns don't change with it. Avoid "a" or "an" before the word, because of "an oven"
- [x] **DECIDED: a °C/°F switch beside the large current temperature.** It isn't in Preferences. *Default: °C*
  - Applies to everything on screen: readings, targets, limits, preferences, the chart, hints, faults, logs, and the profile list. Always show the unit beside the number
  - It only changes what's shown, so it works at any time, even during a run. Each browser remembers its own choice, so one person's switch doesn't change another's screen
  - The firmware works only in °C, including messages and run logs. The web page converts, so the control and safety code doesn't change. Fault messages contain °C now, so the page needs the readings as numbers
  - Switching never moves or rescales the lines on a chart. Only the gridlines and their numbers change
  - Convert differences without the 32 offset: a 25°C band is 45°F, not 77°F. This affects the wait, the catch-up setting, and rates
  - **DECIDED: each profile is saved in the unit it was edited in, and says which,** with `"unit": "C"` or `"unit": "F"`. The firmware converts it to °C when loading, and the page shows it in whichever unit the user has chosen
  - **The editor has its own °C/°F switch, labelled "This profile's unit".** It's separate from the dashboard's: the furnace's readings stay in the unit the user prefers, and neither switch changes the other. A new profile starts in the unit chosen on the dashboard. An existing one opens in the unit it was saved in, even if the dashboard shows the other. Switching converts every number in the editor, and whichever unit is active on Save is the one it's saved in
  - The firmware refuses a profile with no unit instead of guessing, because 500 meant as °F is 260°C. Add the unit to the sample profiles in the same change
  - Save to 0.01 of a degree, so converting back and forth never drifts
  - A profile's description is the user's own text and isn't converted
  - Test that 1500 typed as °F never reaches the furnace as 1500°C, for manual holds, profiles, uploads, and limits
- [x] **Say what to check for each fault,** and move the readings to a smaller second line. For example:
  - *Now:* "301 SSR stuck on: current while commanded off (power self-test step 3, kiln 206.7 °C, case 25.6 °C, 30.0 A)"
  - *Recommended:* "**SSR stuck on.** Current is flowing while the SSR is switched off. Isolate the furnace at its disconnect, then replace the SSR." Smaller: "Code 301, self-test step 3, kiln 206.7°C, case 25.6°C, 30.0 A" <- "Error 301: SSR stuck on: current while commanded off" simple as that.
  - **DECIDED:** use the short form, "Error 301: SSR stuck on: current while commanded off". The readings go in the log, and what to check goes in the wiki
  - **DECIDED:** 301, 304, 402, and 403 also show "Switch off at the disconnect now." K2 should already have cut the power, except in 403, where K2 itself may be stuck. This is a second safeguard
- [x] **Number the steps after a fault:** 1. Fix the cause. 2. Press Clear Fault. 3. Press ON at the furnace. 4. Set the mode to Profile and press Start to resume
- [x] **Explain K1 and K2 where they appear:** "heater contactor (K1)", "main contactor (K2)"
- [x] **Preferences: use plain names, units, and a short explanation.** The page shows names from the config file, such as `MAX31855_Error_Grace_Count`, with no units. `Thermal_Runaway` 15 is minutes, `Sensor_Stale_Time` 2000 is milliseconds, and `Low_Temp_Max_Power` 50 is a percentage. Recommended: "Minutes at full power without a rise before a fault: 15 min"
  - **DECIDED:** plain English on the page, with the technical detail behind a "?" beside each setting. It opens on a tap or a key press as well as on hover, because phones have no hover
  - For example, `MAX31855_Error_Grace_Count` becomes "Bad temperature readings allowed: 5". Behind the "?": "The MAX31855 thermocouple chip reports an error when a thermocouple is broken or shorted. This many errors within the time below is a fault. One bad reading is usually electrical noise. Setting name: MAX31855_Error_Grace_Count"
- [x] **DECIDED: separate the profile wait from the full power catch-up.** `Profile_Wait` and `PID_Temp_Threshold`
  - "Wait for the furnace when it's behind or ahead by": 25°C by default, at least 3°C. Outside it the profile clock waits. **0 turns the wait off**, and the "?" explains that dwells then count down even if the furnace hasn't reached temperature
  - "Use full power when it's colder than the target by": 25°C by default, under Advanced. Outside it the PID hands over to full power, or to no heat when too hot
  - **A profile can override the wait** with an optional `"wait_within"` in its file, in the same unit as its targets. 0 turns the wait off for that profile. Without it, the preference applies. The same limits are checked when it's saved and loaded
  - **DECIDED: overridden or not is a separate thing from the value.** If `wait_within` is missing, the profile isn't overriding, and it follows the preference, including later changes to it. If it's there, the profile is overriding, even if its value happens to match today's preference
  - The default is never written into a profile. The editor has a switch, "Use the default from Preferences (now 25°C)". Turning it off shows a box for the profile's own value; turning it back on removes `wait_within` from the file.
  - The dashboard says which value is in use while waiting, for example "Waiting for the furnace to get within 10°C of its target (set by this profile)"
  - The override is saved with the copy of the loaded profile, so a resumed run keeps it. Manual holds have no clock, so the wait doesn't affect them
  - Test each one changing without the other, wait off with catch-up on, and an override surviving a restart
- [x] **DECIDED: the user types in their line voltage,** with common values offered as examples: 120, 208, 230, 240, and 480 V. Any other value can be typed. It's used only to work out power and energy. This is the existing `Supply_Voltage` setting
  - **DECIDED: until a line voltage is entered, leave out every figure that needs it:** kW, energy in run logs, on the Profiles page, and in the Last Run card, and the energy per minute graph. The last run's time stays. The Power card still shows the percentage. Only the Energy card stays, with "Enter your line voltage to track energy." and a link to Preferences
  - *Firmware:* `Supply_Voltage` is 240 by default and can't be empty, so the energy would be wrong for anyone on another voltage. Make it empty by default and allow empty. The firmware already counts amps × time and multiplies by the voltage only for display and logs, so entering the voltage during a run gives the energy for the whole run. Leave `kwh` blank in log rows until then
- [x] **Preferences: use the right kind of control.** On/off switches instead of 0 and 1, lists for choices such as Wi-Fi mode
- [x] **Preferences: put everyday settings first,** and safety, PID, and power circuit settings under "Advanced"
  - **DECIDED:** the settings of the main and case thermocouples are under "Hardware", not "Advanced"
  - The PID group holds Kp, Ki, Kd, the integral limit, the full power catch-up, and the SSR cycle time. The gains stay per °C whatever the display unit, and the page says so. The mockup shows a sample of the preferences; the real page must have every one
  - **DECIDED:** the PID window can be any length above 0, **0.1 seconds by default**, to be confirmed on the real furnace in Phase 5. It exists already as `PID_Window`, with 5 s by default and 1 s as its minimum; call it "PID window, in seconds". The firmware work is in section H
  - **DECIDED: recommend a range under the box, and never enforce it:** "Recommended for your SSR: 0.1 to 1 seconds." Outside it, show a clear warning, with an icon and its own background, for as long as the value stays there. Saving still works. The "?" links to [choosing a PID window](docs/user/pid-window.md) in the wiki
    - *Shortest:* 5 pulses long. The user enters the SSR's switching time, and a pulse is taken as that or half a mains cycle, whichever is longer. A 20 ms SSR gives 0.1 s
    - *Longest:* 1 s, or the shortest if that's higher. This comes from the elements, not the SSR
  - **DECIDED: say on the page, not just behind the "?",** that the shortest pulse is half a mains cycle, 0.5 × (1 ÷ line frequency): 8.3 ms at 60 Hz, 10 ms at 50 Hz. For good resolution a window should be at least 5 pulses long
  - **DECIDED: explain the trade-off there too:** a longer window makes lights flicker more slowly, which may be less annoying, but the elements cool and reheat more, which can shorten their life
  - **Why so short:** no temperature reason was found for a longer one, and there's evidence that short windows help the elements
    - **Published tests:** Watlow ran identical cartridge heaters to failure at different cycle times. With a 5 s cycle they lasted 450 hours; with an SCR switching in under a second, over 7,000 and still running. An SSR in the same chart lasted 4,000, apparently at 1 s. "Any cycling over one second shortened the life of the heater significantly" ([brochure](https://cdn11.bigcommerce.com/s-ca10qrhzok/content/documents/watlow-scr-controller.pdf), page 4, and [summary](http://www.i-marshall.co.kr/catalog/watlow/w_con02/html/scr_control.htm)). Kanthal also recommends thyristor control over on-off for element life, and about 20% less surface load with on-off ([handbook](https://www.kanthal.com/globalassets/kanthal-global/downloads/a-resistance-materials-handbook_kanthal-alloys_eng.pdf)), but gives no cycle time for wire elements
    - Watlow's [SSR datasheet](https://www.instrumart.com/assets/Watlow-SSR-Datasheet.pdf) recommends a cycle of a tenth of a second for longer heater life, on page 1
    - Those were accelerated tests by a company that sells the controllers, on cartridge heaters at 110 W/in² (17 W/cm²), about ten times a typical furnace element's load. Expect the same direction here, but a much smaller effect
    - No published test of window length against furnace temperature was found. *Calculated:* a furnace that heats at 10°C a minute at full power ripples by about 0.004°C with a 0.1 s window, 0.04°C with 1 s, and 2.5°C with 60 s
    - Estimated swing in element temperature at 50% power, the worst case, for resistance wire at a typical 1.5 W/cm². Calculated from typical material figures, not measured, and the longest windows read high:

      | Wire | 0.1 s | 1 s | 2 s | 5 s | 10 s | 60 s |
      |---|---|---|---|---|---|---|
      | 1 mm | 0.3°C | 3°C | 6°C | 15°C | 30°C | 180°C |
      | 2 mm | 0.2°C | 1.5°C | 3°C | 8°C | 15°C | 90°C |
      | 3 mm | 0.1°C | 1°C | 2°C | 5°C | 10°C | 60°C |

    - **Lights may flicker** on the same supply at any window length; only the rate changes. People notice it most at about 9 times a second, close to a 0.1 s window. Compare lengths on the real furnace. The page's "?" says to try another window if it's annoying
- [x] About page: describe heat treatment instead of ceramics and glass, and link to the real repository. The links are still placeholders. The first paragraph looks like PIDKiln's wording, so rewrite it for the licence too
  - **DECIDED:** link to the GitHub wiki. Fixed text here doesn't assume the equipment: say "heat treatment controller", or "furnace, kiln, or oven"

**D. Make it work on phones and tablets, and for everyone**

- [x] **Reactive layout: the page rearranges itself for the screen's size and shape. Agree the mockups before building**
  - **Mockups to review:** [frontend/docs/mockups](frontend/docs/mockups/README.md)
  - Done with CSS alone, with no new library. The page already partly does this, with one breakpoint at 768 pixels
  - **DECIDED, phone:** made for loading a profile, starting, stopping, watching progress, and setting a manual temperature. Everything else works there, but is designed for larger screens
  - **DECIDED, phone held sideways:** the chart fills the screen, with temperatures and Stop in a strip down the side
  - **DECIDED, phone menu:** Dashboard, Profiles, Logs, and More. Preferences, System, and About are under More
  - Test every page and state automatically at these sizes: phone 390×844 and 844×390, small phone 360×640, tablet 768×1024 and 1024×768, laptop 1366×768, and desktop 1920×1080
  - At each size, check that nothing runs off the side, no controls overlap, no text is cut off, Stop is on screen without scrolling, and touch targets are big enough. Save a screenshot of each for looking over
  - Run the phone and tablet sizes in WebKit too, the engine behind Safari on iPhones and iPads
- [x] Phone layout: kiln temperature, target, state, and Stop fixed at the top; the menu along the bottom with names; cards in one column
- [x] Touch targets at least 44 pixels high. The small buttons are about 22, and Delete sits right beside Edit
- [x] White on the red and orange buttons has a contrast of about 2.8 to 1. The usual minimum is 4.5 to 1. Use darker red and orange, or dark text
- [x] Don't rely on colour alone: "Case" and "Env" (now Board Temp) are two similar greys on the chart
  - **DECIDED:** design for colour blindness. Chart lines differ by dash pattern and thickness and carry their name; states and faults have an icon and words, never just red or green
  - Take the test screenshots with simulated red, green, and blue colour blindness as well
- [x] **DECIDED: light and dark both, following the device's setting.** Check contrast automatically in both. The chart has its own fixed colours, so it needs a set for each
- [x] Label every input for screen readers, and show clearly which control has the keyboard focus
  - *Not checked:* real phones and tablets, a screen reader, and pinching the chart. The tests save a picture of every page and state in `build/screenshots`

**E. Smaller improvements: run log charts, energy, and current drift**

- [x] Save and error messages in the page instead of browser pop-ups. A question never covers Stop
- [x] View a run log as a chart with its energy and result. It was raw text in a pop-up, cut off at 2,000 characters
  - Show the whole run: planned and actual temperature, power below, events marked on the chart and listed, and the result, run time, highest temperature, and energy at the top. See the mockup
- [x] Work out the energy from a table of the element current
  - **DECIDED:** energy = line voltage × current from a table × time the SSR is on. It replaces adding up the measured current every cycle
  - Count time only while K1 and K2 are closed. Show "Calibrate the current sensor to see energy" until it's calibrated, instead of a figure from the default factor
  - The current sensor still checks every SSR switch for faults. Only the energy figure stops using it
  - **DECIDED: the table holds the current for each 50°C band,** because an element's resistance changes with temperature. One clamp meter reading sets the sensor's scale. After that, the furnace fills in each band by itself the first time it heats through it
  - Until a band has a value, show "Energy: calibrating..." with a link to the wiki. Keep the SSR on-time meanwhile and add its energy once the value is known, so the total loses nothing
  - **DECIDED: the energy table follows the elements as they age.** Each run updates every band it heats through, averaged with earlier runs so one odd reading doesn't move it much
  - **A second copy, the reference, is kept from calibration** and never changes by itself. The drift reminder and the 30% current limits compare against it. Without it, there would be nothing to measure the ageing against
  - A band reached for the first time long after calibration takes its reference from the nearest band, adjusted for the drift so far
  - Entering a new clamp meter reading, or pressing Recalibrate after changing elements, starts both again
  - Save the tables to flash at the end of a run, and when a band is first filled
- [x] **DECIDED: tell the user when the current has drifted, but only when it's certain.** Compare with the reference for the same temperature band, so heating up doesn't look like drift
  - Each run gives one figure: the middle value of the drift across all the bands it heated through. Ignore runs that covered fewer than 3 bands
  - Notify only when 5 runs in a row are past the 10% step in the same direction. Noise or a day of low line voltage can't set it off. The 5 results survive a restart
  - At 10% away, show "Element current has changed by 10% since calibration. Recalibrate the current sensor." It could mean worn elements, a different line voltage, or a sensor problem; the wiki explains how to tell
  - It can be dismissed, and comes back only at the next 10% step: 20%, then 30%. It never stops a run. A preference turns it off for good
  - The 30% current limits, which are safety checks, stay on whatever that preference says. They compare against the reference
- [x] Mark changed preferences, and keep Save visible without scrolling through all 50
- [x] Hide empty sections on the System page
- [x] Put the kiln temperature and state in the browser tab's title, for example "512°C RUNNING"

**F. Keep history and logs in order without a clock or the internet**

The ESP32 has no battery-backed clock, so after a restart it doesn't know the time. **It must work fully without internet.** The furnace has its own clock that always goes up, even across restarts. The time of day is only used to show dates.

- [x] **Control never uses the time of day.** Profiles, waits, and fault checks already use elapsed time
- [x] **Record history by time since startup, always.** When the page asks for history, the furnace also sends its own time since startup now. The page works out each point's age from that and counts back from the computer's or phone's clock, so the newest point lines up with now
- [x] **Each browser that connects tells the furnace the time.** The furnace uses the first one after a restart to put dates on run logs, and fills in what it recorded before then
- [x] **DECIDED: prefer internet time (NTP) over a browser's.** Use it whenever the Wi-Fi network has internet. If a browser set the time first and NTP answers later, NTP replaces it and corrects this run's dates. A browser never replaces NTP. The furnace never waits for either
- [x] **Across a restart, the furnace can't know how long it was off** until it gets the time. Points from before the restart keep their dates if the time was known then. Otherwise the chart joins them on with a marked gap, "Restarted, time off unknown"
- [x] Number the run logs, so their order never depends on dates. Until a log's date is known, show "Date unknown"
- [x] **DECIDED: the furnace works in UTC, and the page shows local time.** Browsers know both, so the page sends UTC and converts everything it shows, including run logs, to the viewer's own time zone and daylight saving. The furnace never needs to know the time zone
  - Downloaded log files stay in UTC, marked with a "Z"
  - *Done:* removed the GMT offset, daylight saving, and initial date and time preferences
- [x] A wrong clock on someone's phone can only put wrong dates on logs. Test with no internet, a restart in the middle of a run, a browser that connects hours later, and two browsers whose clocks disagree

**G. Teach the simulator the new behaviour, and test it**

Each item needs a control in the simulator's strip on the page, a unit test, and a browser test.

- [x] **Lid:** open and close it. While it's open, cut K1's coil as the real wiring does, and cool the furnace faster. Include a chattering switch, a broken wire, and the two contacts disagreeing
- [x] **Lid time limit:** test 15 minutes at high speed, for profiles and manual holds, and closing the lid just before and just after the limit
- [x] **Element current that changes with temperature,** and with line voltage, so the energy table has something to learn. Add worn elements, to test the 10% reminder and the 30% limits
- [x] **Board temperature** separate from the room and the case. Today it's a fixed value
- [x] **Clock:** start with no known time, then set it from a browser or from simulated internet time, in either order
- [x] **Jumping, start temperature, and a hot start,** including a furnace that can't cool below the room temperature
- [x] **SSR pulses** reported for each PID window, at window lengths of 0.05, 0.1, 2, 60, and 600 seconds, with a stuck SSR and a failed element at each. Include the delay to the next zero crossing, the current sensor's settling time, and pulses too short to check
- [x] **Switching times:** the simulated SSR, K1, and K2 take a set time to switch, separate from the preferences. Test just inside and just outside the limit for each
- [x] **Falling behind:** a furnace too weak for its ramp, so the profile waits. Check the solid purple line, Run Time, the log, and the last run, including a run started part way and stopped early
- [x] **Firmware version:** report a real one, and a different one after a simulated update
- [x] **Lighter and heavier furnaces,** so the PID window, the PID gains, and later the auto-tuner can be tried on both
- [x] Update `bdd/simulator.feature`, the simulator README, and the hardware simulator in Phase 4.6 to match

**H. Switch the SSR from a hardware timer, and check its current on short pulses**

- [x] **Firmware: switch the SSR accurately and safely.** Built in the shared library (`SsrTimer`) and tested in the simulator. The ESP32 driver for it is in Phase 5
  - **DECIDED: switch the SSR from a hardware timer, not the control loop.** The loop runs every 0.1 s, which limited the SSR to 0.1 s steps. The loop still works out the power every 0.1 s and hands the timer the on time and window
  - **DECIDED: the timer needs the control loop's permission.** By itself a hardware timer keeps going when the loop stalls, which would leave the heat pulsing with nothing in control
    - "Permission" is a time limit in shared memory. After each good cycle the control loop writes "allowed until 1 s from now", along with the on time and window. It never waits for the timer
    - The timer's callback, which runs inside its interrupt, compares that limit with the clock before every switch-on, and at least every 10 ms while the SSR is on. Once it has passed, it switches the SSR off and keeps it off until the loop writes a new one. 1 s, because a flash write can hold the loop up for 0.4 s
    - Use the GPTimer driver, whose callback runs in the interrupt. An `esp_timer` callback normally runs in a task, which could stall too
    - Stop, faults, and the lid switch the pin off directly, without waiting for the timer
    - If interrupts stop too, the timer can't switch off. The ESP32's interrupt watchdog then resets the chip, after 0.3 s by default, and a reset turns the SSR off. Behind both is the external watchdog, which drops K2 after about 8 s
    - The interrupt must keep running while flash is written (`CONFIG_GPTIMER_ISR_CACHE_SAFE`), or a pulse could last up to 0.4 s too long
    - Test each case: stop the loop with the SSR on and with it off, block interrupts, and write to flash during a pulse
  - **DECIDED: make each pulse a whole number of mains cycles,** although an SSR can do half of one. Half cycles that always fall the same way add up to a DC current, which can upset the current transformer. The firmware measures the line frequency from the element current, so there's still no setting for it. A 0.1 s window then has 6 steps at 60 Hz and 5 at 50 Hz
    - **How to say it to users:** "Mains power flows one way, then the other, 60 times a second (50 in some countries). The controller always switches the heat on for complete back-and-forth cycles, so the two directions stay balanced and the current reading stays accurate."
    - *Example at 60 Hz:* a 0.1 s window is exactly 12 half cycles. With 5 of them on, 3 are positive and 2 negative, in every window. At 30 A that leaves about 2 A of DC, which can magnetise the transformer's core and make it read wrong
    - Current and energy don't need every pulse measured: energy is the time on × the current from the table, and the current is sampled on the check pulses. Whole cycles still help, because the transformer's core is magnetised by every pulse, measured or not, and that can carry over into the next measurement
    - They also make the time on exact. A zero-crossing SSR rounds any other length to the next crossing, so the time asked for isn't quite the time delivered
  - **Carry the remainder over,** so the average power is right at every length. *Bug found in the current code:* leftover time is rounded instead. With a 2 s window, 12% becomes 15% and 96% becomes 100%. With a 0.1 s window, 72% becomes 50%. Test every whole percentage at 0.05, 0.1, 0.5, 1, 2, 5, and 60 s
  - **DECIDED: check the SSR's current only on pulses of about 60 ms or more:** the SSR's switching time, 20 ms, plus 2 mains cycles of measuring, up to 40 ms. Shorter pulses count as neither a pass nor a failure
  - **DECIDED: check at least every 5 s.** If no pulse was long enough, hold the SSR on or off for one check, and take the time back from the next windows so the average power stays the same. No on check is possible at 0%, and no off check at 100%
  - *Repeat checks:* a check that fails now repeats every `PID_Window`, so at 0.1 s three failures would trip in 0.3 s. While the SSR isn't switching, repeat every 5 s instead. **DECIDED:** while it's switching, count at most one check of each kind per second
  - **DECIDED: no safety margin is added to the times.** The user enters what the datasheet says, and changes it if it doesn't work

    | Preference | Default | Where it comes from |
    |---|---|---|
    | SSR switching time, `SSR_Switch_Time` (replaces `SSR_Settle_Time`, 250 ms) | 20 ms | one mains cycle at 50 Hz, the limit given for a 100 A 3-phase SSR (United Automation LN3P100). A 100 A Crouzet lists 8.33 ms, half a cycle at 60 Hz |
    | Contactor settling time, `Contactor_Settle_Time` (as now) | 250 ms | **DECIDED:** kept slow, because it's only used at each start and stop. A Schneider LC1D115 with an AC coil closes in 20 to 50 ms and opens in 6 to 20 ms; with a DC coil, up to 75 ms. An LC1D95 with a DC coil closes in up to 130 ms. 250 ms covers them all, with a small relay in front |

    - The datasheet figures are from web search results, except the Crouzet, so check them against the real parts
    - Fault 303, too much current, doesn't wait at all
  - Remove the rule that the SSR's time must be less than half the window
  - **DECIDED:** a new power takes effect at the next window. A pulse is never cut short, except when heating stops altogether. Kilns are slow enough for that not to matter
  - The library works out the pulses, so the simulator can test them. Only the timer itself is ESP32 code
  - No phase-angle control, which switches part way through each half cycle. It needs a zero-crossing detector and a random-turn-on SSR, and causes electrical interference
  - **DECIDED: DC heaters aren't supported.** The planned current transformer can't measure DC, and an AC SSR can't switch it off. Say so in the hardware guide
  - Send the page one SSR report per window or per second, whichever is longer. Below 1 s, the System page draws the current while on and the average power for each second, because single pulses would merge
  - Store the setting in milliseconds as now, and change `config.conf`, `API.md`, and the tests to the new default

**DECIDED**

- Do all of A to H now
- Light or dark follows the device
- "Board Temp" instead of "Env". It's the MAX31855's own cold junction temperature, and the board sits near the case, so it runs hotter than the room. Take it from the kiln's chip. Rename `env_temp` in the message format to match

**Done when:** you've approved the wording, every state has been checked at desktop, phone, and tablet size, and the `bdd/` scenarios use the new labels.

## Phase 4.6: Build a second ESP32 that stands in for the furnace hardware

A second ESP32 wired to the main one. It stands in for K1, K2, the SSR, both thermocouple chips, the current transformer, the watchdog, and the furnace buttons. Its console sets conditions and shows what the main ESP32 is doing. It's in [firmware/hardware-simulator](firmware/hardware-simulator/README.md), with its wiring and commands.

- [x] Furnace model shared with the PC simulator, so both behave the same: `firmware/lib/FurnaceBench`
- [x] Console: set temperatures, break any part, press buttons, open the lid, cut the power; show SSR duty, contactors, watchdog pulses, and sensor reads
- [x] Offer the same faults and conditions as the PC simulator: the lid switch chattering, disconnected, or with its two contacts disagreeing; room temperature, line voltage, element wear, heater power, heat capacity, and how long the SSR, K1, and K2 take to switch
- [x] Pretend to be two MAX31855 chips on one bus. Real ones release the shared data line while they aren't selected. It isn't confirmed that an ESP32 does, so the guide has a check, and a 74HC125 buffer to add if it doesn't
- [x] A 50 or 60 Hz signal for the current sensor input, switched at the zero crossings, including one past the ADC's range. Its size is a placeholder until the current transformer, burden resistor, and bias voltage are chosen (Phase 9): `set ct` and `set ct-middle` change it
- [x] Warn when K1 moves while the SSR is on
- [x] Wiring guide, using the main ESP32-S3's own USB port for JTAG. Stopping in a debugger also stops the watchdog pulses, so the simulated watchdog can be switched off
- [x] Unit tests on the PC, and a build in CI. CI runs only when started by hand
- [ ] Try it on a real ESP32: the guide's "First checks", with a scope or a meter. So far it has only run in an emulator

## Phase 4.7: Design and build a front panel: screen, Start and Stop buttons, and encoder

So the furnace can be run while standing at it, with no computer, phone, or Wi-Fi.

**Decide first**

- [x] **DECIDED:** an SSD1306 OLED and an EC11 encoder. *Recommended:* connect the screen by I2C
  - I2C needs 2 pins. SPI needs 3 or 4, even when sharing wires, and would share the thermocouples' bus, where a fault in the screen could stop the temperature readings
  - I2C is slower, about 25 ms for a full screen at 400 kHz, which is plenty for text and menus
  - Keep the cable short and away from the contactors' wiring. If the screen stops answering, the furnace carries on without it
  - Still to check: that the screen can be read from where you stand, and its temperature limit near the case. Link the datasheets
- [x] **DECIDED:** what the panel can do: load a stored profile, start, stop, choose the start point, hold a temperature, change mode, and clear a fault. Writing profiles and changing preferences stay on the web page
- [x] **DECIDED:** the main controller is an ESP32-S3, which has enough pins for the panel. The pins are in Phase 5's table. The original ESP32 is the hardware simulator, because it needs a DAC
- [x] **REVIEWED:** the drawn screens, [panel.html](frontend/docs/mockups/panel.html), with a knob and buttons that work
  - Only START can start the heat, and it needs a second press. The knob only chooses. Jumping while running works the same way
  - STOP acts at once from any screen
  - Every main screen shows a knob and "MENU" in the bottom right corner, and turning or pressing the knob opens it. Label the knob "MENU: turn and press" on the panel itself
  - If the screen has dimmed, the first turn or press only brightens it. STOP and START still act
  - Start point: "Choose start point" is the first line of the menu when a profile is loaded. Turn to move the marker, press to set it, then START twice. START on the graph skips the setting step. While running it's "Jump to a point"
  - **DECIDED:** it goes back to the main screen after 30 seconds untouched. `Panel_Timeout` in Preferences changes this, from 5 to 600 seconds
  - Turning the knob quickly moves 5 times as far, on the graph and for temperatures
  - Dim the screen after 10 minutes untouched, and shift the picture a pixel now and then, because an OLED wears where it's lit. Using it or a fault brightens it
- [x] **DECIDED:** a 2.42 inch screen, 128 by 64 pixels. The temperature is about 12 mm tall and the small text about 3 mm
- [x] Check which chip the 2.42 inch screen has: an SSD1309, which works with the SSD1306 driver

**Build**

- [x] Menus in the shared library ([Panel](firmware/lib/HeatTreatFurnace/Panel/)), with unit tests. They use the same commands, allowed-command list, and refusal messages as the web page
- [x] Always show the state and temperature, and the target when there is one. A fault, open lid, or main power off takes over the main screen and says what to do
- [x] Stop acts at once from any screen. Start says what it will do first, and needs a second press, at least half a second later, so a bouncing or double press can't start the heat
- [x] Debounce the buttons and encoder. A button that's stuck when the furnace starts up does nothing, and START is ignored while STOP is held
  - **DECIDED: a button stuck at startup is a fault,** 601 START, 602 STOP, or 603 the knob, if it's still closed after 3 seconds. It trips K2 and can't be cleared until the button opens
- [x] Show the furnace's name and IP address. Phase 5 fills them in
- [x] Use the chosen equipment type. The panel has its own temperature unit (`Panel_Unit`), because the web page's °C/°F switch belongs to each browser
- [x] A virtual panel in the PC simulator, opened with "Front Panel" beside the other simulator controls, with browser tests
- [x] Panel buttons and knob in the hardware simulator (`panel start`, `panel right 3`). Three of its input wires moved to make room, and need 10 kΩ pull-downs: see its [wiring](firmware/hardware-simulator/README.md#wiring)
- [x] Add the pins and behaviour to [control-architecture.md](firmware/docs/control-architecture.md)
- The screen driver and wiring are in Phase 5, the user guide in Phase 8, and the panel's labels in Phase 9

## Phase 5: Run the controller on the real ESP32: sensors, outputs, storage, and Wi-Fi

- [x] Replace the demo in `firmware/esp32/main`; fix its CMake files, which name a missing `Log.cpp` and `../components`. It now switches the outputs off and opens the storage. The rest is added below
- [x] Make the library build as an ESP-IDF component as well as on the host
  - An ETL or fmt error throws, nothing catches it, and the ESP32 restarts with its outputs off
  - fmt's regional number formats are turned off (`FMT_USE_LOCALE=0`). They aren't used, and added about 225 KB
- [ ] Look for other unused code once Wi-Fi and the web server are in: check the size of each component with `idf.py size-components`, and turn off ESP-IDF options that aren't needed
- [ ] **Make it fit in RAM.** This is tighter than flash. In the trial build, `FurnaceApp` needs 127 KB and the history 58 KB. After those and ESP-IDF's own code and data, about 25 KB is left for Wi-Fi, the web server, and the tasks, and Wi-Fi alone needs more than that. The largest parts are the message handler (45 KB, mostly 12 KB message buffers) and the profile store (20 KB), and several stores each keep their own 6 KB text buffer that could be shared. **DECIDED:** assume the module has PSRAM, keep the history and buffers there, and optimise later. The control loop stays in internal RAM. PSRAM is turned on for quad modules (R2). An R8 module needs `CONFIG_SPIRAM_MODE_OCT`
- [ ] **Review the vendor header warnings together with the user.** They're hidden for now
  - *Old-style casts* in ETL (`array.h`, `private/pvoidvector.h`) and in ESP-IDF's macros (`esp_attr.h`)
  - *Conversions that may change a value* in fmt (`format.h`, around lines 2537 to 2600): a 64-bit number put in a 32-bit size
  - ETL and fmt are marked `SYSTEM` in the library's `CMakeLists.txt`, which hides theirs only. ESP-IDF's come from macros used in our own files, so `LittleFsStorage` is built without `-Wold-style-cast`, and our code there isn't checked for it either
  - To see them again: remove `SYSTEM`, add `-Wold-style-cast` to that component, and build `firmware/esp32`
- [x] Check the ESP32 app against MISRA C++:2023 as well, with CodeQL and Espressif's clang-tidy. All 93 findings are fixed in the code, with no new exceptions. It's a rule for the drivers below too
  - The storage code overflowed the main task's stack while cleaning up after a power cut, and restarted for ever. Fixed, and the power-cut test now reports crashes and fails if less than 1 KB of stack is left. **Measure the stack left in every task added below**
- [x] Update `LogBackend` to the current logging interface, as `EspLogBackend`; drop spdlog
- [x] Fix the library's `LogBackend::ShouldLog`, which was inverted: it rejected the messages its comment says to keep
- [x] Set the target to `esp32s3`
  - **DECIDED:** assume there's enough flash, and optimise later. The layout still fits 4 MB, so it runs on any module
  - *Measured with a trial build* that links the whole library, Wi-Fi, web server, updates, NTP, and the screen, SPI, I2C, and ADC drivers: 1.04 MB, optimised for size. The web page adds 0.09 MB compressed. *Expected when finished:* 1.2 to 1.4 MB for each 1.6 MB app slot
  - With 4 MB of flash, run logs get about 0.4 MB. At 10 seconds a row that's about 15 hours of heating, then the oldest logs are deleted. 30 seconds a row gives three times as much
  - 8 MB or more removes the limit. Check the board with `esptool.py flash_id`
- [x] Partition table with two app slots for updates (1.6 MB each) plus storage (768 KB); add `sdkconfig.defaults`
- [x] Evaluate https://github.com/digiexchris/esp-max318-thermocouple for bugs and suggest fixes to be submitted upstream. Check that it doesn't depend on Arduino, and that it supports two sensors on one bus
  - *Reviewed v1.0.0 plus later commits, up to `9792b30`.* It builds for the ESP32-S3 with ESP-IDF 5.5.7, needs no Arduino code, and allows two sensors on one bus (up to 3). Not tried on hardware
  - *MAX31855, to fix upstream, most important first:*
    1. `read()` returns true when the thermocouple is open or shorted, along with a temperature. A caller that only checks the return value uses a bad reading
    2. A dead chip that sends all zeros reads as a valid 0°C
    3. The chip's straight-line error isn't corrected. The code has a "todo" for it. See the next item
    4. The chip temperature limits are checked before the chip temperature is read, so they use the previous value, or an unset one on the first read
    5. Each read with a fault allocates memory for its text, and the SPI driver may allocate a buffer too, because the receive buffer isn't guaranteed to suit DMA. `SPI_TRANS_USE_RXDATA` avoids the second
    6. `SPIManager`'s default bus settings are all zero, which means GPIO 0 for every pin
    7. `averaging_samples` is accepted but does nothing on the MAX31855, though the header says it's done in software
    8. Failing to add a device is only caught by an `assert`, which does nothing if assertions are turned off
  - *MAX31856, to fix upstream, most important first:*
    1. `oc_fault_type` is never sent to the chip, so its open circuit check stays off. A broken thermocouple isn't reported
    2. The settings are only written once. If the chip resets, such as from a dip in its supply, it stops converting and the registers go back to 0. That reads as 0°C with no fault. Each read should check that the settings are still there
    3. `read()` returns true when there's a fault. While the chip reports a voltage fault it stops converting, so the temperature returned is an old one
    4. The thermocouple type, cold junction offset, and fault mask settings are ignored. Only type K works, because it's the chip's default
    5. `enableFault` and `disableFault` are swapped, so setup ends with every fault masked. The status register still shows them, so only the chip's FAULT pin is affected
    6. Averaging 4 samples sets 8, and 8 sets 16, because of wrong bit patterns
    7. Setup reads and writes register 8, a temperature limit, where it means register 0. It does no harm, because the limit is written again afterwards
    8. A missing chip only logs a warning, and setup still reports success. There's no setting for 50 Hz mains
  - **DECIDED:** the driver supports the MAX31855 and the MAX31856, and the kiln and case sensors can be different chips on the same bus. ESP-IDF's SPI driver allows it, because each device has its own SPI mode
  - The MAX31856 needs a data line to the chip as well (SDI), on GPIO 18. The MAX31855 doesn't use it
  - [x] *The hardware simulator can be either chip, with any thermocouple type* (`chip kiln max31856 b`). It needs one more wire, from the main ESP32's GPIO 18 to the simulator's GPIO 36. It has only been tested on a PC, with our driver reading it
  - **DECIDED: always set a MAX31856's temperature limits to the range of its thermocouple type.** Some chips start with them at zero instead of the datasheet's values, and then report an error at any temperature. The driver sends them each time it sets up a chip, and every read checks that they're still there. The simulated chip starts with them at zero too
  - **DECIDED:** our own driver for both chips, on Espressif's SPI driver, instead of the component. *Built* as `Sensors/Thermocouple` in the shared library, and `SpiDevice` for the ESP32. Only the simulators and unit tests have used it so far
    - GPIO 10 selects the kiln's chip and GPIO 11 the case's. In the preferences, each has its own chip, thermocouple type (K, J, N, R, S, T, E, or B), offset, averaging (MAX31856 only), and how many bad readings in how long make a fault. These replace the shared `MAX31855_Error_*` preferences. The mains frequency is shared
    - `MAX_Temperature` can't be above what the kiln's thermocouple type can measure: 760°C for J, 400°C for T, and 1000°C for E
    - Type B needs a MAX31856, and can't be used on the case. The chip's datasheet gives its range as 250°C to 1820°C, so a cold furnace shows its lowest value, and a profile has to start above that
    - A bad reading never replaces the last good temperature. All zeros and all ones are bad readings
    - Every read of a MAX31856 checks its settings. If they're gone, it's set up again, and the reading is stale until it answers
  - [ ] *On the bench:* read a real MAX31855 and MAX31856 on the same bus, in ice water and boiling water. Unplug each thermocouple, each chip, and the MAX31856's supply during a run. Measure how long a control cycle's reads take
- [x] **Correct the MAX31855's thermocouple curve.** The MAX31856 corrects its own, so leave that alone. The MAX31855 assumes a type K thermocouple gives exactly 41.276 µV/°C, and its datasheet says to correct the result. Against NIST's type K table, with the board at 25°C, it reads:

  | Real temperature | 250 | 400 | 550 | 700 | 850 | 1000 | 1100 | 1200 | 1300 |
  |---|---|---|---|---|---|---|---|---|---|
  | Error in the reading, °C | -3 | -2 | +3 | +7 | +6 | +1 | -6 | -16 | -30 |

  - Reading low at the top is the dangerous direction: when it shows 1200°C the furnace is hotter than that, and the maximum temperature limit acts late too
  - *Built* in the shared library for every type except B, from the chip's reading and board temperature, with NIST's equations. Tested against values from NIST's tables
  - The hardware simulator sends what a real MAX31855 would, with the same error
- [x] Ignore contact bounce on the K1, K2, watchdog latch, and lid inputs, by reading them every millisecond and accepting a change after 20 ms. *Built* as `ContactInputs`, and `Sensors/Debouncer` in the shared library, which the panel's buttons use too. The panel's buttons and knob already are. It matters most for K2: one reading of "open" while heating is a fault that has to be cleared at the furnace
  - [ ] *On the bench:* if the inputs are isolated from AC, they may pulse at the line frequency even while closed. Check with a scope, and wait longer than one cycle
- [x] Report why a thermocouple can't be read (`Readings::kilnError` and `caseError`: open circuit, shorted to ground, or shorted to the supply) from the chip's fault bits. The MAX31856 only reports open circuits. Messages already show it
- [ ] Components: connect `Thermocouple`, `SsrDriver`, `CurrentSensor`, and `ContactInputs` to the control loop through `IFurnaceIo`. `app_main` only starts the last three so far. The full list: the thermocouple readings, SSR, K1, and K2 trip relay outputs (energised while there's no fault), feedback from both contactors, current sensor on ADC1, watchdog pulse, storage, Wi-Fi, HTTP/WebSocket transport, time sync
- [x] **SSR driver:** run `SsrTimer` from a GPTimer callback, which runs in the interrupt, and set the alarm to the time it returns
  - *Built* as `SsrDriver`. On an emulated board it kept switching while the flash was held for 95 ms out of every 100, and switched off 999 ms after the last command
  - `CONFIG_GPTIMER_ISR_CACHE_SAFE` is set, and `SsrTimer` and what it calls are in RAM, so a flash write can't make a pulse up to 0.4 s too long. `firmware/tools/check_interrupts.py` follows every call from the interrupts and fails if any uses the flash
  - Keep the interrupt out while the control loop passes a command or reads the status
  - Off switches the pin off directly, before anything else
  - When it asks for a measurement, note the time, and take the RMS of the 2 mains cycles that ended then. Also report the highest 2 cycle RMS since the last read, for fault 303
  - [ ] *On the bench*, with a scope on the SSR's pin, which the emulator doesn't have: stop the loop with the SSR on and with it off, block interrupts, and write to flash during a pulse
- [x] **Sample the element current fast enough to measure it.** *Built* as `CurrentSensor`, and `Sensors/CurrentSampler` in the shared library. Only the shared part is tested, because the emulator has no ADC. Use the ADC's continuous mode at 20,000 samples a second, about 333 per mains cycle at 60 Hz. The ESP32-S3 allows 611 to 83,333. The minimum to see 60 Hz at all is 120 a second, but an accurate RMS needs 20 or more per cycle
  - Work out the RMS over 2 whole mains cycles, with the zero offset removed: 33 ms at 60 Hz, 40 ms at 50 Hz. Measure the line frequency from the same samples during the power self-test. Start timing from when the SSR's pin changes, not from the control loop
  - It keeps sampling during flash writes (`CONFIG_ADC_CONTINUOUS_ISR_IRAM_SAFE`). The interrupt does the adding up every 5 ms, so no long buffer is needed
  - The scale is a placeholder in Kconfig until the current transformer is chosen: 18 mV per amp around 1.65 V, the same as the hardware simulator
  - [ ] *On the bench:* run the app on a real ESP32-S3 and check the current against the hardware simulator's. Measure how long the interrupt takes
  - [ ] *On the bench:* run the self-test and SSR checks 100 times on good hardware with the datasheet times. There should be no failed checks. If there are, look at the current sensor's settling time first
  - A signal that is missing, or rests more than 0.2 V from its mid-point, is a sensor fault (305), in any mode
  - [ ] *Proposed:* refuse a `Current_Max` above what the sensor can measure, because it would never trip. Work out how the firmware knows that limit when the current transformer is chosen, see Phase 9
- [ ] **Choose the default PID window on the real furnace.** Hold a temperature, with the same load, at windows of 0.05, 0.1, 0.5, 1, 2, and 5 s
  - Record the temperature ripple, the power needed to hold, the current reading and failed checks, the SSR's heatsink temperature, and whether lights flicker on the same supply
  - Element life can't be tested this way. It would take thousands of hours, so that part rests on Watlow's tests
  - Update the default, the recommended range, and the [guide](docs/user/pid-window.md) from the results
- [ ] **DECIDE: how the element current is measured and kept, once it can be tried on real elements.** Energy, the 10% reminder, and the 30% fault limits all depend on it, so it needs to be right. The simulator can't settle it, because its elements follow a tidy datasheet curve
  - *How it works now:* a table with one current for every 50°C. Calibrating with the clamp meter sets the sensor's scale and clears the table. After that, 5 good SSR checks at a temperature fill in its entry while the furnace heats normally. Each later run moves an entry a quarter of the way to what it measured. "Clear Saved Element Current Curve" clears the table but keeps the sensor's scale
  - **DECIDED: first test whether the current transformer can track the whole of every pulse,** from the shortest one, a single mains cycle, up to always on. Compare it with a clamp meter or a scope. If it can, measure the energy directly from every pulse, and the table isn't needed for energy
    - The 30% fault limits and the 10% reminder would still need something to compare with. Decide then what that is
  - **If it can't, add a calibration routine.** Heat at full power from cold to the highest working temperature, and record the current all the way. Cool down, then do it again with a dwell every 50°C, long enough to settle, and record that. From the two, work out the right current for what the furnace is doing at any moment
    - Why two passes: the elements are always hotter than the furnace while heating, and by more at full power than while holding. That's fine, as long as the same furnace temperature and power always give the same current. The two passes show whether they do
  - **DECIDED: ageing and line voltage are told apart by time.** The reminder needs 5 runs in a row, and there's rarely more than one run a day, so a day of low voltage can't set it off. A supply that stays lower for good would, and recalibrating is right then too
- [x] Implement `IFileStore` on LittleFS, as `LittleFsFileStore`. `Write` writes a temporary file and renames it, so a file is replaced completely or not at all
  - Tested on emulated boards by `firmware/esp32-test/run.sh`, including 60 power cuts at random moments
  - It formats the partition only if it's blank. Damaged storage is left alone, so its files can still be recovered, and nothing is saved
- [ ] Tell the user when the storage can't be read, and give them a way to format it
- [ ] Create `FurnaceApp` with a history buffer of 2,880 points at 30-second intervals, and call its `Flush` before a planned restart
- [ ] Get the time over NTP, from the servers in the preferences, and pass it to `FurnaceApp::SetInternetTime` whenever it arrives. Nothing waits for it
- [x] Outputs are set to off first thing at boot
- [ ] Copy each incoming WebSocket message to a buffer aligned to 8 bytes before passing it to `FurnaceMessageHandler`. FlatBuffers reads numbers straight from it. The simulator's web server doesn't align them, which a PC tolerates, so fix it there too
- [ ] Report the System page's details from the ESP32, with the names listed under Debug Info in `API.md`, and build the firmware version into its app with `GetFirmwareVersion`
- [ ] Control task alone on core 1 at high priority; Wi-Fi, web server, files, and logs on core 0. Network loss never affects control
- [ ] Start pulsing the external watchdog well within its 8 s timeout after boot, and show in the UI when its latch has tripped
- [ ] Keep the K2 trip relay off at boot until the first control cycle finds no fault
- [ ] Internal task watchdog watches the control task and reboots on timeout. The ESP-IDF default only prints a warning
- [ ] The control task pulses the external watchdog (TPS3431, 100 nF for about 8 s) after each good cycle, never through PWM
- [ ] Wi-Fi station mode with access-point fallback for first setup
- [ ] Serve gzipped frontend files from flash
- [ ] Firmware update with rollback, refused unless the furnace is OFF
- [ ] HTTP endpoints as in `API.md`: use `GetUpdateRefusal`, tell the browser the update succeeded before rebooting, and refuse requests from other websites, including WebSocket connections
- [ ] **Front panel:** connect the shared `FrontPanel` to a real screen, knob, and buttons
  - **DECIDED:** the screen is an SSD1309. Use ESP-IDF's own SSD1306 driver in `esp_lcd`, which the user has confirmed works with it
  - Pass `PanelInput::GetStuckButton` to the control loop in `Readings`
  - Call `PanelInput::Sample` about every millisecond, and pass what it `Take`s to `FrontPanel::Handle` on the network task. Wake that task when there's an event, so STOP isn't delayed
  - Draw the screen from a low-priority task on core 0, only when the picture changes. A missing or failing screen must not delay anything else, and it should come back when reconnected
  - Lower the brightness while `IsDimmed`
  - Pass the furnace's name, address, and Wi-Fi state to `SetNetwork`
  - **Check which EC11 it is:** turn it slowly and count. Most give one full cycle for each click, as `PanelInput` expects. Some (30 clicks, 15 pulses a turn) give half a cycle, so only every second click would count
  - Fit the filter from the EC11's datasheet (resistors and capacitors on A and B). `PanelInput` handles up to 5 ms of bounce in tests, but electrical noise from the contactors is another matter
  - *On the bench:* pull the screen's cable during a run, hold each button at power-up, and turn the knob fast to look for missed clicks
- [ ] Require login for control, preferences, and firmware update; no shipped default password

**ACCEPTED:** pins, set in Kconfig. These are placeholders to confirm before wiring:

| Signal | ESP32-S3 GPIO |
|---|---|
| SSR | 4 |
| Heater contactor K1 | 5 |
| Fault trip for K2 | 6 |
| Watchdog pulse | 7 |
| Thermocouple chips SCK / MISO | 12 / 13 |
| Thermocouple chips MOSI (MAX31856 only) | 18 |
| Kiln CS / case CS | 10 / 11 |
| Element current (ADC1, usable alongside Wi-Fi) | 1 |
| K1 / K2 feedback (isolated, high = closed, external pull-downs) | 15 / 16 |
| Watchdog latch tripped | 17 |
| Lid switch (high = closed, external pull-down) | 21 |
| Screen SDA / SCL (I2C) | 8 / 9 |
| Encoder A / B / push | 40 / 41 / 42 |
| Panel Start / Stop | 2 / 14 |

**DECIDED:** use LittleFS, from the third-party component `joltwallet/littlefs`, instead of the documented SPIFFS. It's pinned to the commit of its stable release v1.23.4.
**DECIDED:** prefer Espressif's drivers, and ask before adding any third-party dependency.

**Done when:** the firmware builds in CI, boots to OFF, and passes the bench checks below.
- [ ] An allowed-addresses preference for connecting from another furnace's page. The live connection refuses pages from anywhere else, or any website you visit could control the furnace. The simulator doesn't check this yet

## Phase 5.5: Tune the PID automatically

For users who don't know PID tuning. Placed after the ESP32 app because its results only mean something on a real furnace. The control code is shared, so it can be written and tested in the simulator first.

- [ ] **How it works:** you choose a typical working temperature and press Tune. It heats to just below that, switches the power up and down a few times, measures how the temperature responds, and works out the PID values
- [ ] Aim for little overshoot, not the fastest response: overshoot can ruin a part
- [ ] It's a heating state like a manual hold: ON is needed, the power self-test runs first, and every limit, fault check, and the low-temperature power cap still apply. Stop ends it at once
- [ ] Give up with a clear reason if the temperature overshoots too far, the response is too irregular, or it takes too long
- [ ] Show the old and new values, and save the new ones only when the user accepts. Keep the old ones so they can be put back
- [ ] Page: plain instructions (run it empty or with a typical load, and expect it to take hours), with progress and time left
- [ ] Tests: simulated furnaces that are small, large, slow, and noisy. The tuned values must hold within a few degrees and stay under an overshoot limit on each

**DECIDE**

- One set of PID values, or separate sets for low and high temperatures? A furnace behaves differently at 200°C and 1000°C. *Default: one set first, tuned at your usual temperature*

**Done when:** a tuned run on the real furnace follows its profile without hand adjustment.

## Phase 6: Add the remaining web page features from `frontend/PLAN_SPA.md`

- [ ] Go to the dashboard after loading a profile
- [ ] Add and remove points on the profile graph. Moving them is in Phase 4.5
- [x] Back up and restore everything in one file: preferences, every profile, the sensor calibration, the element current curve, and each profile's last run
  - **DECIDED:** after the file is checked, the page asks for confirmation, lists what will be replaced, and says it can't be undone. Restoring then applies everything, with nothing further to save
  - The page and the furnace check the whole file before anything changes. It's refused while heating
  - Profiles that aren't in the file are kept. A backup made before the sensor was calibrated leaves the calibration and curve alone
  - Not in the file: passwords, which the furnace never sends, and run logs, which are large
- [ ] Configurable state broadcast interval
- [ ] Event markers on the chart (start, stop, segment). The run logs have these events; the history doesn't
- [ ] Loading states and notifications. Mobile layout and accessibility moved to Phase 4.5

## Phase 7: Write the missing developer documentation

- [ ] Replace `StateTransitionTable.md` with a link to `control-architecture.md`
- [ ] Update `API.md` (HTTP sections), `ARCHITECTURE.md`, and `DEVELOPMENT.md`, which still describe the old design and the Node simulator. The WebSocket messages in `API.md` are done
- [x] Delete the documents about the deleted state machine: `firmware/docs/fsm-gap-analysis*.md`, `mode-centric-refactor-plan.md`, `simulator-plan.md`, and `firmware/lib/HeatTreatFurnace/Pid/PLAN.md`
- [ ] Update `firmware/README.md` for v5.5.7 and the real layout
- [x] Correct the simulator description in `CLAUDE.md`
- [ ] Correct the rest of `CLAUDE.md`: it names CppUTest (tests use doctest) and `firmware/components/` (the code is in `firmware/lib/`)
- [x] Remove `platformio.ini`, which was set up for the Arduino framework

## Phase 7.5: Check every document against the finished code

The design changed a lot along the way. Read every document in the project against the finished code and the decisions here, and correct or delete what's out of date. Phase 7 writes what's missing; this phase checks everything.

- [ ] **Architecture:** `ARCHITECTURE.md` and `control-architecture.md`. Turn "planned" and "proposed" notes into what was built, and remove replaced designs
- [ ] **Developer:** `API.md`, `DEVELOPMENT.md`, `firmware/README.md`, the simulator README, `misra-deviations.md`, `THIRD-PARTY.md`, and the mockups README. Run every command and example they give, in a fresh dev container
- [ ] **Planning:** this file, `frontend/PLAN_SPA.md`, `frontend/BUGS.md`, and `firmware/docs/web-asset-serving-plan.md`. Move decisions that still matter into the architecture documents, then ask before deleting finished plans
- [ ] **AI rules:** `CLAUDE.md`, `.claude/rules/`, `.aiassistant/`, and `.github/instructions/`
- [ ] **Behaviour:** each `bdd/` scenario matches the app, or is marked as not built
- [ ] **User guides:** the drafts in `docs/user/`, before Phase 8 builds on them
- [ ] **Code:** comments, preference descriptions in `config.conf`, and message format comments
- [ ] Search everything for old names: profile, Debug page, Env, Housing, Clear, SPIFFS, CppUTest, the Node simulator, ESP-IDF v5.5.1, and the reboot button
- [ ] Check that pins, default values, fault codes, and message names match the code. Where practical, keep each in one place and link to it
- [ ] Check in CI that links between documents work

**Done when:** every document has been read against the code, and someone new could set up, build, and run the simulator from the documents alone.

## Phase 7.7: Create the folder of Markdown pages behind the GitHub wiki

The web page already links to wiki pages that don't exist. This phase makes the folder they come from, with enough on each page that no link is dead. Phase 8 writes the rest. It doesn't depend on any other phase, so it can be done sooner.

- [ ] Create `docs/wiki/`, with one Markdown file for each page. GitHub names each page after its file, so `PID-Window.md` becomes `/wiki/PID-Window`
- [ ] `Home.md` with links to every page, and `_Sidebar.md` for the menu
- [ ] Move the drafts there from `docs/user/`, renamed to match the web page's links: fault codes, profile file format, and choosing a PID window. Update the links to them in this plan and the other documents
- [ ] Write the pages that the web page links to and that have no draft: `Element-current` (why it changes, calibrating, clearing the saved curve, and the reminder) and `Energy` (how it's worked out, and what each figure covers)
- [ ] A test that every wiki link in the web page has a file in `docs/wiki/`, and that links between the pages work
- [ ] A script that copies the folder to the wiki. A GitHub wiki is its own git repository, separate from this one, so the folder here is the original and changes made on GitHub's website would be overwritten
- [ ] **You:** switch the wiki on in the repository's settings and create its first page there. GitHub doesn't create the wiki's repository until then
- [ ] **You:** run the script to publish, now and after each change

**Done when:** every help link in the web page opens a page with an answer.

## Phase 8: Write the user guides, and publish them as a wiki

For the person building or running the furnace, not the developer. **DECIDED:** it's published as the project's GitHub wiki, and none of it is stored on the controller. The pages live in `docs/wiki/`, from Phase 7.7. Until then, drafts are in `docs/user/`. Plain words, no code, and the same names as the buttons on screen.

- [x] First draft of the [fault codes](docs/user/fault-codes.md): what each one means and what to check
- [ ] Update the fault codes with the final Phase 4.5 wording, and link each fault message in the web page to its entry in the wiki. The message itself must say enough to act on, because the link needs internet. A test checks that every code in the firmware is on the page
- [ ] A page on using the front panel: opening the menu, running a profile, choosing the start point, jumping, and holding a temperature
- [ ] Fill in the pages from Phase 7.7, and publish them
- [ ] `README.md` for the project: what it is, pictures, what it can and can't do, and links to the guides
- [ ] Quick start: ON button, load a profile, Start, Stop, and what a normal run looks like
- [ ] Everyday use: modes, manual hold, resuming after a stop, fault, or power cut, run logs, and energy
- [x] First draft of the [profile file format](docs/user/profile-format.md), which the upload error links to
- [x] First draft of [choosing a PID window](docs/user/pid-window.md): what it does, the recommended range, the calculations, and every source with how far it was checked
- [ ] PID window: check the sources marked as seen only in search results, look at Watlow's chart itself, and replace the calculated figures with measured ones after Phase 5
- [ ] Writing profiles: ramps, dwells, how waiting for temperature makes a run longer, and worked examples for hardening and tempering
- [ ] Preferences: every setting, its units, its default, and when to change it
- [ ] Safety: what the controller protects against and what it doesn't, isolating the furnace before working on it, and regular checks such as pressing OFF to see that K2 opens
- [ ] Hardware safety and wiring guide, from section 3 of `control-architecture.md`: power path, self-resetting case thermal switch in the K2 coil circuit, E-stop, ON/OFF buttons and latch, fused ESP32 supply from ahead of K2, watchdog chip with its latch, LED, trigger filter, and RESET button, snubbers on the K1 and K2 coils, and an independent kiln over-temperature controller
  - [ ] **Work out and document how to choose the current transformer,** together with the circuit in Phase 9. Guide the user from their element current to a transformer and burden resistor, so the signal fits the ESP32's ADC range, and can never exceed what the pin survives
    - **DECIDED: it must read the overcurrent limit accurately, without flattening.** Size it from the highest current the firmware has to judge, not the normal one: the trip point (30% above the calibrated current, or `Current_Max` before calibration) plus a margin, using the peak of the wave, 1.41 × the RMS current
    - A short circuit may flatten the reading, which is fine: with the range sized past the trip point, a flattened reading is still above it. Check that the transformer's core doesn't saturate so far that its reading drops back below the trip point
    - Cover how to centre the signal within the ADC's range, protection against spikes (zener, TVS, or clamp diodes), never leaving the transformer's output open, and a meter check before connecting the ESP32
    - Unchecked notes to start from are in `build/handover/current-sensor-notes.md`, which isn't in git
- [ ] Commissioning: first power-up checks, current limits, current sensor calibration, and PID tuning
- [ ] Setup: flashing the first time, Wi-Fi, password, and firmware updates
- [ ] Troubleshooting for problems without a fault code: can't connect, Start is disabled, ON does nothing, or the watchdog LED is lit

**Done when:** someone who hasn't seen the project can wire it, set it up, run a profile, and recover from a fault using only these guides.

## Phase 9: Design the schematic, choose the parts, and maybe a circuit board

Turn section 3 of [control-architecture.md](firmware/docs/control-architecture.md) into a circuit someone else can build. The bench hardware for Phase 5 can be wired by hand first; what's learned there goes into this design.

- [ ] Find out whether the schematic can be drawn in KiCad through a KiCad MCP server, or by generating the files directly. Otherwise, provide a complete connection list to draw it from
- [ ] Label the front panel. The knob says "MENU: turn and press". Its START and STOP can't be mistaken for ON, OFF, or the E-stop, which stay wired directly and work without the ESP32. STOP on the panel is a command, not a safety device
- [ ] **Schematic,** covering:
  - Power: fused supply from ahead of K2, regulators, and the RESET button
  - ESP32-S3 module, with its USB port for flashing and JTAG
  - Both thermocouple chips, each a MAX31855 or MAX31856, and their thermocouple connectors
  - SSR driver, K1 coil driver, and K2 trip relay, each held off by a pull-down during reset
  - External watchdog with its latch, relay, LED, and trigger filter
  - Isolated inputs: K1 and K2 feedback, and the lid switch
  - Current sensor: burden resistor, mid-point, and spike protection
  - Mains side: K1, K2, SSR, E-stop, ON and OFF buttons, case thermal switch, and coil snubbers
- [ ] **Parts list with exact part numbers.** For each: why it was chosen, its rating against what the circuit needs, a link to the maker's datasheet, and an alternative if it's out of stock
  - Read each datasheet itself, not a search summary, and record the figures used. Keep a copy of each link's document name and revision, because links break
  - Replace the default SSR and contactor times in Phase 4.5 with those from the chosen parts
  - Choose the current transformer here, for the wiring guide in Phase 8
- [ ] Check the pins against the schematic, and correct the placeholder table in Phase 5
- [ ] **Circuit board, if wanted (left until later):** keep mains and low voltage well apart, with the spacing worked out for 240 V. Allow for the heat near the case, and add test points and mounting holes. Pass KiCad's electrical and design rule checks
- [ ] Have the design reviewed by someone qualified in mains equipment before ordering or building
- [ ] Build one, then repeat every hardware check below on it

**DECIDE**

- A custom circuit board, or ready-made modules wired together? **DECIDED:** hand-connected modules for testing. The board is left until later
- Should mains wiring go on the board at all? *Default: no. Only low voltage and coil control go on it, and K1, K2, and the SSR are mounted separately*

**Done when:** someone could order every part and build the controller from the schematic and parts list alone.

## Automated tests, and checks on the real hardware

**Automated:** host unit tests, simulator browser tests, frontend typecheck, and ESP32 build on every change.

**On hardware (you; I can't test these).** Do these in order, with no heating element until the last step:

1. Outputs stay off through power-up, reset, and flashing
2. Thermocouple reads correctly at room temperature and in boiling water
3. Unplugging either thermocouple trips a fault and opens both contactors
4. SSR duty cycle matches the reported percentage, using a lamp as the load
5. Halting the control task triggers the internal watchdog and leaves outputs off
6. The external watchdog drops K2 with its input held high, held low, and disconnected. The latch holds after the pulse: ON does nothing and the LED stays lit until RESET is pressed. A short press of RESET always clears the latch and restarts the ESP32. Switching K1 and K2 repeatedly doesn't trip it, and it always powers up untripped
7. K2 stays open after every trip and reset until ON is pressed, and stays closed through Stop, Off, and a change of profile. K1 opens at every stop. Pressing ON never starts heating by itself
8. The case thermal switch and E-stop each drop K2 with the ESP32 unpowered or halted
9. The power self-test passes on good hardware and catches each of these when simulated: SSR bypassed, K1 bypassed, element disconnected, and current sensor disconnected. Good hardware passes 100 times in a row with the datasheet switching times
10. The longest control-cycle delay during history saves is recorded and well below both watchdog timeouts
11. A supervised low-temperature run, then PID tuning

The software cutoff does not replace an independent hardware over-temperature cutoff. An SSR can fail closed, so fit one before unattended use.

## Order of the phases

Phase A comes first; Phase 0 can run alongside it. Phases 0 to 4.7 run in sequence, and Phases 5 and 5.5 follow them. Phase 6 needs Phase 4. Update documentation alongside each phase, use Phase 7 to write what's missing, and Phase 7.5 to check every document against the finished code. Phase 7.7 sets up the wiki's folder, and can be done at any time. Phase 8 follows, once the wording is final. Phase 9 comes last, and Phase 8's wiring guide is finished with it.
