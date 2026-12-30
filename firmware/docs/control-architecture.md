# Control Architecture

**Status: agreed 2026-12-27.** Phase 1 builds the control core from section 2. The task list is in [PLAN.md](../../PLAN.md).

## 1. Control architecture

One control task runs every 100 ms, using real elapsed time. Each layer answers one question:

| Layer | Question | Doesn't know about |
|---|---|---|
| `ModeController` | What does the operator want? Gives a target, or none | Pins, faults |
| `ProfileRunner` | What is the target at this point in the profile? | Modes, pins |
| `HeaterController` | How much power reaches the target? (existing PID) | Modes, pins |
| `SafetyMonitor` | Is heating allowed? Latches faults | Modes, profiles |
| `OutputGate` | The only code that touches the contactor, SSR, trip, and watchdog pins | Everything above |

**Cycle:** read sensors → check safety → accept or refuse commands → get target → calculate power → set outputs → publish snapshot → pulse watchdog.

**Rules:**
- Heat needs a target **and** no fault **and** a fresh reading **and** both contactors confirmed closed. It is recalculated every cycle; no "heater on" flag is stored
- A fault cuts the power and goes to the Fault state, which refuses everything except Clear Fault. Clearing it goes to Off and never resumes heating
- Network code only submits commands and reads the snapshot. Each command gets a real reply: accepted, or refused with a reason
- The snapshot lists the commands currently allowed, and the UI offers only those. A late command is refused and the run continues
- Core 1 runs only the control task. Wi-Fi, web server, files, and logs run on core 0

**Flash writes pause both cores.** Confirmed in the ESP-IDF docs and source: while the main flash is erased or written, tasks on both cores stop. A 4 KB erase is typically 45-100 ms and at most 400 ms (Winbond W25Q32FV, a common 4 MB part; check the chip on your module). The kiln changes far too slowly for this to matter, provided that:
- Control uses real elapsed time, so a late cycle causes no PID or profile error
- History lives in RAM: 24 hours at 30 seconds is 2,880 points, about 58 KB at 20 bytes each (time, kiln, target, case, power, current, place in the profile, and whether it was waiting or the lid was open). It's saved to flash in batches every 5 minutes, so a power cut loses at most 5 minutes
- Logs and run metrics (current, power, energy) are batched the same way. The control task never writes to flash itself: it hands data to a task on core 0
- Firmware updates are only allowed in Off. The ESP32 confirms the update to the UI and then reboots itself. There's no reboot command: use RESET at the furnace
- Watchdog timeouts are well above the longest pause

**Flash wear isn't a concern at these rates.** Estimated for 4 MB flash with two 1.5 MB app slots, about 180 free 4 KB blocks, and 100,000 erases per block:

| Written | Erases per day, running nonstop |
|---|---|
| Place, every minute | 4,320 |
| History, every 5 minutes | 864 |
| Run log with metrics, every 5 minutes | 864 |

That's about 34 erases per block per day, or 8 years of heating 24 hours a day. At 8 hours a day it's over 20 years. It assumes 3 erases per save, which should be pessimistic, and that LittleFS spreads the writes evenly. Two things would change it: a nearly full storage partition, or saving every few seconds. So old logs are deleted to keep at least a quarter of the storage free.

**Kept:** PID, message format, simulator, interfaces, most test scenarios.
**Replaced:** the ten ETL state classes, `EventQueueManager`, and the events. Commands go in a small fixed queue; a loaded profile waits in one separate slot.

## 2. States and transitions

`–` means refused, with a reason. "Start" is the command in the UI. Start and Set temp marked * also need the furnace switched on at its ON button; otherwise they are refused with "press ON at the furnace". "Checking" is the power self-test, described below.

| State | Load | Clear | Start | Set temp | Stop | Off | Switch mode |
|---|---|---|---|---|---|---|---|
| Off | Profile: Ready | – | – | – | no change | no change | yes |
| Profile: Empty | Ready | – | – | – | no change | Off | yes |
| Profile: Ready | Ready (replaces) | Empty | Checking * | – | no change | Off | yes |
| Profile: Checking | – | – | – | – | back to Ready, Stopped, or Completed | Off | yes, power off |
| Profile: Running | – | – | – | – | Stopped | Off | yes, heat off |
| Profile: Paused (lid open) | – | – | – | – | Stopped, or as for Checking | Off | yes |
| Profile: Stopped | Ready | Empty | Checking, then resumes * | – | no change | Off | yes |
| Profile: Completed | Ready | Empty | Checking, then restarts * | – | no change | Off | yes |
| Manual: Idle | Profile: Ready | – | – | Checking * | no change | Off | yes |
| Manual: Checking | – | – | – | updates target | Idle | Off | yes, power off |
| Manual: Holding | – | – | – | updates target | Idle | Off | yes, heat off |
| Manual: Paused (lid open) | – | – | – | – | Idle | Off | yes |
| Fault | – | – | – | – | no change | no change | – |

Changing a preference that affects control is accepted in every state except Checking, Running, Holding, and Paused. It takes effect at once, and keeps the calibration, any fault, and the place in the run. Other preferences, such as Wi-Fi, can be saved at any time.

Start and Set temp marked * are also refused while the lid is open, with "The lid is open. Close it first."

**Jump** sets the place in the profile, in seconds from its start. It's accepted in Profile: Ready, Stopped, Completed, Running, and Paused.

- While Running or Paused, it's the same run, with no new self-test, and K1 doesn't move
- While Stopped, a later Start carries on with the same run from the new place, unless that's in the first 20% of the profile, which begins a new one. Going back to exactly where it stopped always resumes. Completed becomes Ready
- Nothing heats until Start, and Start always begins at the current place
- The ramp in step 1 begins at the profile's own start temperature (`start_temp`, 20°C if it doesn't say), so the planned line is the same wherever the run starts

**A run** lasts from Start until it completes, the profile is cleared or another is loaded, it's started again from near the beginning, or it has been stopped for an hour. Then its real time and energy are saved as that profile's last run. After an hour the place is kept, but Start begins a new run. Time and energy in Manual never count towards it. The run time includes waiting, pauses, and any stop it carried on from.

Calibrate Current is accepted only in Profile: Running and Manual: Holding. Clear Fault is accepted only in Fault.

Any state goes to Fault when a fault trips. Only Clear Fault leaves it, to Off (see Faults).

**Changing mode:**
- Loading a profile from Off or Manual: Idle switches to Profile: Ready. It never starts heating
- Load is refused while checking, running, or holding, and in Fault
- Choosing Profile mode goes back to Stopped if a run was interrupted, Ready if a profile is loaded, otherwise Empty
- Choosing Manual mode goes to Idle
- Choosing the mode it's already in changes nothing, so a stray click can't stop a run
- Off, Manual, and Fault keep both the loaded profile and its place, so a run can be stopped, held at a manual temperature, and resumed
- The place is discarded by loading or clearing a profile, or by completing the run. Jump replaces it

**Contactors:** separate from the modes. Heat needs both closed.

| | Heater contactor (K1) | Main contactor (K2) |
|---|---|---|
| Closes | By firmware, when a run or manual hold starts | By the ON button at the furnace |
| Opens | By firmware, on Stop, Off, mode change, Completed, or a fault | By the OFF button, a fault, power cut, watchdog trip (needs RESET first), E-stop, or case thermal switch |
| Needs a visit to the furnace to close again | No | Yes |

- K1 stays closed for the whole run. Only the SSR switches on and off to control temperature
- Every start runs the power self-test first
- To stop: SSR to 0% first, then open K1 on the next cycle, so its contacts don't break the load current. A fault opens everything at once
- Pressing ON never starts heating by itself
- **How the firmware knows ON was pressed:** K2's feedback contact, on GPIO 16. It shows that K2 is really closed, not just that the button was pressed, so it also covers OFF, E-stop, and a trip. While it reads open, Start and starting a manual hold are left out of the allowed commands, so the UI disables their buttons and says to press ON
- **Feedback level:** high means closed, for both K1 (GPIO 15) and K2. Each input needs an external pull-down, so a broken wire reads as open and blocks heating

### Recovery after a restart

The loaded profile and its place survive a reboot, RESET, or power cut. Heating never restarts by itself: the furnace boots to Off, or to Fault if one is saved. Choosing Profile then goes to Stopped, and Start resumes.

| Saved | When |
|---|---|
| Copy of the loaded profile | When it's loaded or cleared. A copy, so editing or deleting the file can't change a run part way through |
| Place, whether it has been moved, kiln temperature, energy used so far, name of the run log | Every minute while running (`Run_Save_Interval`), and on Stop, a fault, a mode change, completion, or a jump while not running |

- A sudden power loss costs at most a minute of progress. That part of the profile is repeated, never skipped
- On a fault, the outputs open before anything is saved
- On resuming, the profile clock waits until the kiln is back within the temperature band
- The UI shows the kiln temperature now and when it was last saved, so you can decide whether to resume or start again. A kiln that has cooled a long way reheats at full power, faster than the profile's own ramp, apart from the low-temperature limit
- Both files end with a checksum, and the place records the checksum of the profile it belongs to, so a place can never be used with another profile
- A resumed run carries on in the same run log, with a `resume` row, and its energy total continues
- A damaged or unreadable save is ignored: the profile shows as not loaded, or starts from the beginning

### Power self-test

Proves that the SSR and K1 can each cut the power. It runs at every profile start, profile resume, and manual hold, and heating can't begin until it passes. It isn't repeated when the target changes during a manual hold.

| Step | K1 | SSR | Current must be | Proves |
|---|---|---|---|---|
| 1 | open | off | none | Safe starting point; K1's feedback reads open |
| 2 | open | on | none | **K1 blocks current** |
| 3 | closed | off | none | **The SSR blocks current**; K1's feedback reads closed |
| 4 | closed | on | normal for the elements | The elements, SSR, K1, and current sensor all work |

Normal control then takes over, with K1 already closed.

- K1 closes once, which heating needs anyway, so the test adds no contactor wear and needs no limit on how often it runs
- The SSR is switched off, and given its settling time, before K1 closes
- After each switch, the current and K1's feedback get a settling time to reach the expected value. A fault trips only if they're still wrong when it ends
- Step 4 makes the earlier steps trustworthy: a "none" reading means nothing if the sensor is dead, and a dead sensor fails step 4
- The SSR is off whenever K1 moves, so K1's contacts never switch the load
- In step 1, a small reading is the sensor's zero offset and is removed. An offset over 2 A is a sensor fault (305), and enough current to be the elements means K1 isn't blocking it (304)
- A failed step is a fault straight away, with no retries: it trips K2 and goes to Fault
- Stop, Off, or a mode change cancels it and switches everything off
- The UI shows "Checking power circuit" and the result; each result is logged with its readings

**What it can't see:** one shorted SSR channel or one welded K1 pole, because the others in the chain still block the current. It also doesn't test K2, which would need ON pressed again.

### SSR switching

The control loop works out the power every 0.1 s. A hardware timer does the switching, so the loop's own timing doesn't matter. `SsrTimer` in the shared library works out when to switch and when to measure, and the ESP32's driver and the simulator both run it.

- **Permission:** a hardware timer doesn't stop when the loop does, so each command is good for 1 second only. After that the timer switches the SSR off, and keeps it off until the next command. It looks at least every 10 ms while the SSR is on. 1 second, because a flash write can hold the loop up for 0.4 s
- **Stop, faults, and the lid** switch the pin off directly, without waiting for the timer
- If interrupts stop too, the ESP32's interrupt watchdog resets the chip, which turns the SSR off. The external watchdog drops K2 after about 8 s, whatever the ESP32 is doing
- **Whole mains cycles:** every pulse and gap is a whole number of them, and so is the window. A window shorter than one cycle becomes one cycle. The line frequency is measured from the current, so there's no setting; until some has flowed, 60 Hz is assumed
- **The remainder is carried over** to the next windows, so the average power is exact at any length
- **A new power, including 0%, takes effect at the next window.** A pulse is only cut short when heating stops altogether
- `PID_Window` is 100 ms by default, and can be anything from 1 ms to an hour

### SSR checks while heating

While heating, the current is measured each time the SSR has been on or off for long enough:

| SSR | Check | Failed check if |
|---|---|---|
| On | current is flowing | low or no current: failed element, open circuit, or SSR stuck off |
| Off | no current is flowing | current still flowing: SSR stuck on |

- **Long enough** is `SSR_Switch_Time`, 20 ms from the datasheet, plus 2 mains cycles of measuring: 53 ms at 60 Hz, 60 ms at 50 Hz. Shorter pulses count as neither a pass nor a failure
- **At least every 5 seconds.** If no pulse or gap has been long enough, the timer makes one that is, then takes the time back from later windows. It waits until that has been paid back before forcing another, so at very low or very high power the checks are further apart: at 0.1%, about once a minute
- There is no on check at 0%, and no off check at 100%
- **At most one of each kind counts per second** while the SSR is switching, so one brief disturbance can't trip a very short window. While it stays on or off, one counts every 5 seconds

**One failed check isn't a fault.** It logs a warning and adds one to a counter. `SSR_Check_Fail_Limit` failures in a row, 3 by default, are a fault (301 or 302). A passed check resets the counter.

- **On and off checks have separate counters.** With an SSR stuck on, every on check passes, so a shared counter would keep resetting and never trip
- **If the current is still wrong and the SSR isn't due to switch,** the check repeats every 5 seconds and counts again. Otherwise an SSR stuck on at 0% power would never be checked a second time
- A stuck SSR can therefore heat for up to about 15 seconds before the trip, or 3 windows if they're longer than 5 seconds. The temperature limits still apply during that time
- The counters reset when a run or manual hold starts
- Too much current (303) is looked for in every pulse, however short: the driver reports the highest current since the last cycle
- Too much current (303) and current with K1 open (304) are faults straight away, as is any failed self-test step

### Self-test settings

| Setting (proposed name) | Default |
|---|---|
| `SSR_Switch_Time` | 20 ms, from the datasheet. The self-test waits another 40 ms to measure the current |
| `Contactor_Settle_Time` | 250 ms |
| `SSR_Check_Fail_Limit`, failed checks in a row before a fault | 3 |
| `Current_Min` / `Current_Max` while on, until calibrated | 5 A / 60 A, to be set on the bench |
| `Current_Off_Threshold`, below which current counts as none | 0.5 A, to be set on the bench |

### Faults

Any fault, from any state including Checking, goes to the **Fault** state. Clear Fault is the only way out, and it always leads to Off.

| Fault trips during | State after the fault | After Clear Fault | To carry on |
|---|---|---|---|
| Profile: Running, or Checking for a resume | Fault, profile and place kept | Off | press ON at the furnace, choose Profile (Stopped), Start |
| Profile: Checking for a first start | Fault, profile kept | Off | press ON, choose Profile (Ready), Start |
| Manual: Checking or Holding | Fault | Off | press ON, choose Manual, Set temp |
| Any other state | Fault, profile and place kept | Off | choose a mode |

- `SafetyMonitor` holds the latched fault and blocks heating by itself. The Fault state is shown whenever that latch is set, so the two can't disagree, and a mode bug can't bypass a fault
- The SSR and K1 go off and K2 is tripped in the same cycle
- Only the Clear Fault command clears it, and it's refused while the cause is still present. Off doesn't clear it
- The fault is saved to flash, so a reboot or power cut can't hide it. Outputs go off before the write starts. K2 stays tripped after a reboot until the fault is cleared
- The saved record holds the code, message, time, mode and segment, kiln and case temperatures, target, current, and what K1, K2, and the SSR were commanded to do. Contactor feedback is included
- The first fault is kept as the cause. Any that follow are added to the log, and don't replace it. The UI shows the latest one after the cause, for example "; then 403 K2 did not open when tripped"
- Clear Fault is also refused while either contactor still reads closed or current still flows
- If the saved record is damaged, the furnace boots to Fault with code 501, because an earlier fault may have been lost
- Cleared faults stay in the log

**Fault codes.** A code never changes meaning or gets reused, so old logs stay readable. The user's version, with what to check, is [fault-codes.md](../../docs/user/fault-codes.md); update both together.

| Code | Message |
|---|---|
| 101 | Furnace over maximum temperature |
| 102 | Furnace under minimum temperature |
| 103 | Case over maximum temperature |
| 104 | Furnace not heating: no temperature rise |
| 201 | Furnace thermocouple fault |
| 202 | Case thermocouple fault |
| 203 | Furnace temperature reading stale |
| 204 | Case temperature reading stale |
| 301 | SSR stuck on: current while commanded off |
| 302 | No or low current while commanded on: failed element, open circuit, SSR stuck off, or current sensor |
| 303 | Current too high |
| 304 | Heater contactor (K1) not blocking current |
| 305 | Current sensor fault: its zero is out of range, or its signal is missing or doesn't rest near its middle |
| 401 | Heater contactor (K1) did not close |
| 402 | Heater contactor (K1) did not open |
| 403 | Main contactor (K2) did not open when tripped |
| 501 | Saved safety data unreadable: an earlier fault may have been lost |
| 601 | START button stuck on the front panel |
| 602 | STOP button stuck on the front panel |
| 603 | Knob stuck pressed on the front panel |

The message also says when it happened, for example "301 SSR stuck on: current while commanded off (power self-test step 3, kiln 24.8 °C, case 21.0 °C, 11.8 A)".

### Current sensor calibration

Amps = (reading − zero offset) × calibration factor. The zero is measured again at every start, so it's written to flash only along with a new factor.

| Value | How it's found |
|---|---|
| Zero offset | Measured automatically in self-test step 1, when no current can flow. An offset outside a set range is a sensor fault (305) |
| Calibration factor | Set by the user against a clamp meter, once, and again if the sensor or its wiring changes |

**To calibrate the factor:** heat in Manual, read the element current on a clamp meter while the SSR is on, and enter it in the UI. The firmware divides it by its own average reading from recent SSR on periods and saves the result.

- A min/max test alone can find the zero and the normal reading, but not true amps. That needs a reference meter
- Calibration is accepted only while heating, after at least 5 seconds of SSR on time, and only if the factor is between 0.5 and 2.0
- It also records the normal element current, and starts the table of element current described under Energy in section 2. The limits become 30% either side of the table's reference, so losing part of the elements is noticed
- Until it's calibrated, the UI marks amps and kWh as uncalibrated. The on/off checks still work, using the default factor
- kWh also depends on the supply voltage setting, so measure that with a meter too. An error in either carries straight into the kWh figure

### Temperature band and profile wait

Two settings compare the kiln with its target. Both default to 25°C, to be set during tuning.

| Setting | Within it | Outside it |
|---|---|---|
| `PID_Temp_Threshold` | The PID controls the power | The PID is not active and its integral is held at zero: full power when colder, subject to the low-temperature limit, or 0% when hotter |
| `Profile_Wait` | The profile clock runs | The profile clock waits |

- The first prevents windup while the kiln is far from the target. It must be wider than the PID's normal overshoot. 0 turns it off
- The second makes dwell time count only when the kiln is near temperature. It's at least 3°C, or 0 to never wait. A profile can set its own with `wait_within`, and otherwise follows the preference, including later changes to it
- Both apply to the whole run, not only to resuming. A ramp faster than the furnace can follow takes longer than programmed
- Entering the band starts the PID fresh. `PID_Band_Margin` is extra width for leaving either of them, so they don't flicker at the edge
- The UI shows when the profile is waiting for temperature. A cooling segment waits for the kiln to cool naturally, so a target below room temperature would never finish and is rejected

### Low-temperature power limit

While the kiln is below a set temperature, power is capped, so a cold furnace and part heat gently.

| Setting (proposed name) | Default |
|---|---|
| `Low_Temp_Threshold` | 250°C |
| `Low_Temp_Max_Power` | 50% |

- It depends on the measured kiln temperature, not the target
- It caps everything: full power below the band, and the PID's output inside it. It applies to both profiles and manual holds
- Power means SSR duty cycle: 50% is on for half of each `PID_Window`, which gives half the average power. A new power takes effect at the next window. The current while on is still the full element current
- Inside the band the PID stays active while capped, with the cap as its upper output limit. The integral stops growing while the output is at the limit, and can still shrink
- The no-rise check allows for the slower heating while capped
- The power self-test is exempt, since it's on for only a moment
- Above the threshold, a kiln below the band heats at full power, which can be faster than the profile's own ramp

**Automatic changes:**
- Checking → Running or Holding when the self-test passes
- Running → Completed when the last segment ends
- K2 opens without a fault while checking or heating → same as Stop, with a message that the furnace was switched off. The firmware can't tell the OFF button from the E-stop or case thermal switch

**Behaviour:**
- Manual holds its target until Stop, Off, a mode change, or a fault. No profile is involved
- After Stop, Start continues the profile from where it stopped (for example, 2 h 10 min in), even after a spell in Manual or Off
- **Planned (Phase 4.5):** each profile has a start temperature, 20°C by default. Starting at the beginning goes there first, as fast as possible, and step 1's ramp starts from it
- **Planned (Phase 4.5):** the user can start from any point in the profile, or jump to one while Running, forwards or back. A jump keeps K1 closed and needs no new self-test. The furnace goes to that point's target as fast as it can, and the profile clock waits until it's there
- **Nothing needs the time of day.** Control uses elapsed time. History and logs use the furnace's own clock, in seconds, which always goes up, even across restarts (`FurnaceClock`)
  - Dates come from NTP when the network has internet, otherwise from the first browser to connect after a startup. NTP replaces a browser's time, never the other way round
  - A date applies to everything recorded since that startup, and is saved so that it still applies after the next one. The last 32 startups are kept
  - If a startup never learned the time, how long the furnace was off after it can't be known. The page marks that gap
  - The firmware keeps UTC only; the page converts to local time

### Lid switch

Opening the lid stops the heat. Closing it carries on from the same place, with no Start needed.

| When | What happens |
|---|---|
| Lid opens while Running or Holding | SSR and K1 switch off in the same control cycle. The state becomes Paused, and the profile clock stops |
| Lid opens during the power self-test | The test is cancelled, everything switches off, and the state becomes Paused |
| Lid closes while Paused | After 2 seconds closed, the self-test runs, then heating carries on. The profile clock waits until the furnace is back near its target |
| Stop, Off, a mode change, or a fault while Paused | The pause ends as it would from Running, so closing the lid no longer starts anything |
| Lid stays open for 15 minutes while Paused (`Lid_Open_Limit`, 1 to 120) | Same as Stop: Profile: Stopped or Manual: Idle. K1 and the SSR are already off. Carrying on means closing the lid and pressing Start or Hold Temperature |
| Lid open in any other state | Start and Set temp are refused with "The lid is open. Close it first." |
| Restart while Paused | Same as any restart: the furnace boots to Off and needs Start |

- An open lid isn't a fault. K2 stays closed, so nobody has to press ON again
- The time limit counts from when the lid opened, and starts again only after it has been closed long enough to resume heating. It can't be disabled
- Opening acts at once; only closing waits, so a chattering switch keeps the heat off
- The no-rise check starts again after a pause
- Jump works while Paused, and the furnace goes there when the lid closes
- The run log records each opening and closing, and the pause doesn't count as profile time

**Wiring (proposed):** use a switch with two separate normally open contacts that the closed lid holds closed.
1. **One contact in series with K1's coil**, so an open lid cuts the heat even if the firmware has hung. Not K2's circuit: K2 would then need ON after every opening
2. **The other to GPIO 21**, high when closed, with an external pull-down. A broken wire reads as open and stops the heat

- With the lid open, K1 reading open is expected, not fault 401. If the two contacts disagree and K1 won't close, the self-test reports 401
- Mount the switch where a hot lid can't damage it, and so that it can't easily be pressed by hand

**Protocol additions:** a Clear Fault command, Calibrate Current and Learn Current commands, a Dismiss Drift command, the allowed commands, fault code, self-test state and result, waiting-for-temperature flag, position of both contactors, and element current.

**Current in the web UI:** element current on the System page, average power on the dashboard chart, and current in the history. Each run's log records the average current per row and a running kWh total. It's an estimate, using the line voltage from the preferences. The SSR switches on and off, so report both the current while on and the average.

**Energy** is line voltage × element current from a table × the exact time the SSR was on, so pulses too short to measure are counted.
- The table (`ElementTable`) has two currents for each 50°C band. The first is for energy: it's learned from the first 5 good readings in the band, then moves a quarter of the way to each run's average, so it follows the elements as they age
- The second is the reference. It's set when the band is first learned after calibrating, and doesn't move. The 30% current limits and the drift reminder compare against it, using the nearest band that has one. A band first reached after the elements have aged gets the reference it would have had
- Until a band is learned, energy is counted with the last measured current, and the UI says it's calibrating. Calibrating also corrects what this run has counted so far
- A run or manual hold is one measurement. Its drift is the middle value over its bands, and it needs at least 3. A profile run is over when it can no longer resume, not at each stop
- `ElementStore` saves the table and the last 5 results. When all 5 are past a 10% step in the same direction, the UI suggests calibrating again. It can be dismissed until the next step, or turned off with `Drift_Reminder`. It's never a fault
- **New elements:** "Clear Saved Element Current Curve" clears the table but keeps the sensor's calibration. The fixed `Current_Min` and `Current_Max` apply until the first band is learned. It's refused while the sensor isn't calibrated

### Front panel

A 128 by 64 pixel screen, a knob that turns and presses, and START and STOP buttons, so the furnace can be used with no computer. [panel.html](../../frontend/docs/mockups/panel.html) shows every screen.

- It sends the same commands as the web page through the same mailbox, and offers only what the current state allows
- **Only START can start the heat,** and only when pressed again at least half a second after the screen has asked. The knob only chooses. A jump during a run is confirmed the same way
- **STOP acts at once from any screen.** If there's no room for the command, it's sent again until there is. It also cancels a start that's on its way. It's a command, not a safety device: the E-stop and OFF don't depend on the ESP32
- START is ignored while STOP is held, and a button that's already closed at startup does nothing until it's released
- **A button that's closed at startup and still closed 3 seconds later is a fault** (601 to 603). `PanelInput::GetStuckButton` reports it and the driver passes it on in `Readings`, so the control loop trips it like any other. It can be cleared once the button has opened. A button held down later isn't a fault
- Untouched for 30 seconds (`Panel_Timeout`, 5 to 600), it goes back to the main screen and drops any question it was asking
- Untouched for 10 minutes, it dims, and the first turn or press of the knob only brightens it. START and STOP still act. A fault brightens it too
- If the web page changes what a question was about, the question is dropped
- It runs on the network task, in real time. The control loop doesn't wait for it, and works the same without it

## 3. Hardware safety

**Power path, one 240 V circuit with two live conductors.** The contactors and SSR are 3-phase parts with their poles chained, each output feeding the next input.

L1 → K2 poles 1 → 2 → K1 poles 1 → 2 → SSR channels 1 → 2 → 3 → elements → K1 pole 3 → K2 pole 3 → L2

Each contactor then disconnects both live conductors, and the current passes through every pole. With all the poles on L1 instead, the elements would stay live through L2.

Points to know:
- Any one open pole or channel breaks the circuit, so a single welded contact or shorted SSR channel doesn't leave heat on
- The poles aren't fully independent: they share one coil and one moving armature, so a badly welded pole can stop the others opening fully. The SSR channels share one control input and heatsink. Count these as three protective devices, each with internal redundancy, not nine
- A single shorted SSR channel is hidden, because the other two still switch the current. Current sensing only reveals the SSR failing as a whole
- An open contactor is not safe isolation for working on the elements. Use a lockable two-pole disconnect or unplug the furnace

**K1 coil:** driven by the ESP32's heater contactor pin, through a lid switch contact in series (proposed, see Lid switch).

**K2 coil circuit, in series:** E-stop → case thermal switch → OFF button (normally closed) → watchdog relay contact → fault trip relay contact (normally open) → ON button, latched by an auxiliary contact. Any break drops K2 until ON is pressed again.

**Fault trip relay:** the ESP32 keeps its coil energised while there's no fault, which holds the contact closed. A fault, a dead or resetting ESP32, a broken wire, or a failed relay coil opens it and drops K2. Together with K1's own coil pin, a fault opens both contactors.

**Watchdog relay:** separate from the trip relay, with a normally open contact, energised while healthy. A timeout, a failed coil, or a broken wire opens it and drops K2.

**Watchdog latch:** the watchdog chip triggers a latching transistor circuit that turns the relay's driver off and keeps it off. What the chip does afterwards doesn't matter, and ON can't close K2 again until the controller is reset with the RESET button.

- The chip's output also turns the driver off directly. If the latch fails, a timeout still drops K2 for the length of the pulse
- An LED at the furnace shows the latch has tripped and RESET is needed. Its current can also hold the latch on, if it's above the holding current
- The latch state goes to an ESP32 input, so the UI can say "Watchdog tripped: press RESET at the furnace". If the ESP32 is running normally when this appears, suspect the watchdog's wiring
- It must power up untripped, and contactor noise must not trigger it. **Required parts:** an RC filter on the latch's trigger input, and an RC snubber or varistor across K2's AC coil. Do the same for K1's coil
- **RESET button:** a normally closed push button in the control electronics' supply. Pressing it cuts power to the ESP32, watchdog, and latch, which also drops K2. Fit it after the supply's bulk capacitors, on the low-voltage side, so a short press is enough to clear the latch. It must interrupt everything that feeds the latch and the ESP32
- After RESET, press ON to close K2 again. A saved fault still has to be cleared in the UI
- The ESP32 must start pulsing within the timeout after any reboot. A crash loop, or flashing over USB, trips the latch
- The watchdog doesn't reset the ESP32. That's left to its internal watchdog

**ESP32 power:** from the supply side of K2, through its own fuse and small power supply. It stays on whenever the furnace is plugged in, so the UI can show and clear a fault after K2 drops.

**What ON needs:** K2 closes only while E-stop, the case thermal switch, and OFF are all closed, the ESP32 is running with no fault, and the watchdog latch isn't tripped. ON is in series with all of them, so holding it can't override a fault.

- At boot the trip relay stays off until the first control cycle finds no fault, saved or new

**Watchdogs:**
- *Internal:* resets the chip even if both cores hang. Set it to panic and reboot (the ESP-IDF default only prints a warning), shorten the 5-second timeout, and have it watch the control task directly
- *External chip:* TI TPS3431, pulsed by the control task after each good cycle, never by a PWM peripheral
  - It counts only falling edges, so a pin stuck high or stuck low both trip it (confirmed in the datasheet)
  - The datasheet doesn't define a floating input. Add a pull-down on it, so a broken wire reads as stuck low
  - One capacitor sets the timeout: seconds ≈ 0.0774 × nF + 0.055. 100 nF gives about 8 s, 330 nF about 26 s, 390 nF about 30 s. The chip varies by about ±10%, plus the capacitor's own tolerance
  - Use 100 nF (8 s). 30 s would be thermally safe, but 8 s is already about 80 control cycles
  - Tie SET1 high; grounding it, or pulling EN low, disables the watchdog
  - A trip pulse lasts only 170-230 ms, so it triggers the watchdog latch
- Pull-down resistors hold both contactors and the SSR off during reset

**Sensors:** a MAX31855 or MAX31856 each for the kiln and the case, chosen in the preferences; an auxiliary contact input from each contactor, separate from K2's latching contact; one current transformer on the element circuit. Its size, burden resistor, and spike protection are still to be worked out (Phase 9 of [PLAN.md](../../PLAN.md)).

**Faults the firmware detects:**

| Fault | Detected by |
|---|---|
| Furnace over 1200°C, kiln under its minimum, or case over its limit | Thermocouples, configurable limits |
| Sensor failure or stale reading | The thermocouple chips' faults, after a configurable count within a configurable time, set separately for the kiln and the case; reading older than a configurable age |
| SSR stuck on | Current for longer than the settling time while commanded off: at once in the power self-test, or after several failed checks in a row while heating |
| K1 and SSR both stuck on | Current while K1 is commanded open |
| K1 stuck open or closed | Power self-test, and its auxiliary contact disagreeing with its command |
| K2 stuck closed | Its auxiliary contact is still closed after a fault trips it, or at boot |
| Failed element or open circuit | Low or no current while commanded on: at once in the power self-test, or after several failed checks in a row while heating |
| Kiln thermocouple out of place | Current flowing, but no temperature rise |

**K2 rarely opens under test**, so a welded one can go unnoticed. Press OFF regularly and check that the UI reports it open. K1 is tested every time heating starts.

**Sensor faults:** 5 bad readings within 10 seconds are a fault (201 or 202), both configurable. Until then, the last good reading is used while its age grows, and a reading older than 2 seconds is a stale fault (203 or 204).

**K2 at startup:** K2 isn't enabled until its feedback has been seen open. If it still reads closed after the contactor settling time, that's fault 403.

**No-rise check:** a fault if the kiln is more than 5°C below its target and hasn't risen 5°C within a configurable time, 15 minutes by default (`Thermal_Runaway`). Time counts in proportion to power: 15 minutes at full power, 30 at 50%. It applies inside the PID band too. A measured heating test may allow a shorter time, because the current sensor already confirms the elements have power.

**Still recommended for unattended use:** a standalone kiln over-temperature controller with its own sensor, in the coil circuit. Everything else that watches kiln temperature depends on the ESP32.

**Placeholder pins (confirm before wiring):**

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

**Why these pins:** the main controller is an ESP32-S3 ([datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf), tables 2-1 and 2-2).
- GPIO 4 to 7 float at reset and only pull low for about 60 µs at power-up, so with their pull-downs, nothing switches on by itself. GPIO 18, 19, and 20 go high for a moment, so they must never drive the SSR or a contactor
- GPIO 0, 3, 45, and 46 affect how the chip starts, and 19 and 20 are USB, which also carries JTAG. 26 to 37 are used by the flash or PSRAM on some modules, 47 and 48 run at 1.8 V on some, and 38 or 48 drives the LED on some boards. All of these are left alone, so any S3 module fits

**Check on your parts:** that the SSR really switches all three channels (some switch two and pass the third straight through), that the chained SSR's extra heat suits its heatsink, and that K2 has two auxiliary contacts (latch and feedback) and K1 has one. Mains wiring should be reviewed by a qualified electrician.
