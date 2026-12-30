# Fault codes

> Draft. The controller hardware isn't finished, so these steps haven't been tried on a real furnace yet.

When something goes wrong, the controller switches off the heat, opens both contactors, and shows a fault code. It doesn't heat again until you clear the fault and start it yourself.

This page says "furnace" for the furnace, kiln, or oven. The messages use whichever you chose as the equipment type in Preferences.

A message looks like "Error 202: Case thermocouple fault: open circuit". For a thermocouple, the last part says how it failed: open circuit (broken or disconnected), shorted to ground, or shorted to the supply. If something else went wrong afterwards, it's added after "Then".

## What to do after any fault

1. **Read the code and message** on the Dashboard, then find the code below.
2. **Fix the cause.** Before opening the furnace or touching any wiring, switch it off at its disconnect and lock it, or unplug it. The OFF button and an open contactor don't make it safe to work on.
3. **Press Clear Fault** on the Dashboard. It's refused while the problem is still there, while a contactor is still closed, or while current is still flowing.
4. **Press ON at the furnace.**
5. **Carry on:**
   - *Profile:* set the mode to Profile and press Start. It continues from where it stopped. If the furnace has cooled a lot, consider whether the part can still be used.
   - *Manual:* set the mode to Manual and set the temperature again.

Restarting the controller doesn't clear a fault.

If the same fault comes back, stop using the furnace until you've found the cause.

## Switch off at the disconnect straight away

**301, 304, 402, and 403** can mean that a part meant to cut the power is stuck on. Switch the furnace off at its disconnect, or unplug it, before doing anything else. Replace the failed part before using the furnace again.

## Temperature

| Code | Message | What it means | What to check |
|---|---|---|---|
| 101 | Furnace over maximum temperature | The furnace is hotter than its limit, 1200°C unless you've changed it | Let it cool. Check that the thermocouple is sound and the target isn't too close to the limit |
| 102 | Furnace under minimum temperature | The reading is below the limit, -10°C unless you've changed it | A thermocouple wired backwards reads lower as the furnace heats. Swap its two wires. Otherwise, the room may be too cold |
| 103 | Case over maximum temperature | The outside of the furnace is too hot, over 70°C unless you've changed it | Let it cool. Look for blocked ventilation, damaged insulation, or a door that isn't sealing |
| 104 | Furnace not heating: no temperature rise | Power is on, but the temperature hasn't risen 5°C in 15 minutes at full power, or longer at lower power | Check that the thermocouple is inside the furnace, the door is shut, and all the elements are working |

## Temperature sensors

| Code | Message | What it means | What to check |
|---|---|---|---|
| 201 | Furnace thermocouple fault | The furnace thermocouple gave several bad readings close together | Look for a broken thermocouple, a loose connection, or a wire touching metal |
| 202 | Case thermocouple fault | The same, for the thermocouple on the case | The same, for the case thermocouple |
| 203 | Furnace temperature reading stale | There's been no new furnace temperature for 2 seconds | Check the wiring between the thermocouple board and the controller |
| 204 | Case temperature reading stale | There's been no new case temperature for 2 seconds | The same, for the case thermocouple board |

## Heating current

The SSR (solid-state relay) switches the elements on and off to control the heat.

| Code | Message | What it means | What to check |
|---|---|---|---|
| 301 | SSR stuck on: current while commanded off | The elements are drawing current when the SSR should be off | **Switch off at the disconnect.** The SSR has probably failed and needs replacing |
| 302 | No or low current while commanded on | The elements aren't drawing enough current | Look for a broken element, a loose connection, a blown fuse, a failed SSR, or a disconnected current sensor |
| 303 | Current too high | The elements are drawing more current than allowed | Look for a shorted element or damaged wiring. If the elements were changed, check the current limits in Preferences and calibrate again |
| 304 | Heater contactor (K1) not blocking current | Current is flowing although the heater contactor (K1) should be open | **Switch off at the disconnect.** K1's contacts may be welded shut |
| 305 | Current sensor fault | The current sensor doesn't read close to zero with the power off, or its signal is missing or out of place | Check the current sensor and its wiring |

## Contactors

K1 is the heater contactor, which the controller closes while heating. K2 is the main contactor, which you close with the ON button.

| Code | Message | What it means | What to check |
|---|---|---|---|
| 401 | Heater contactor (K1) did not close | The controller switched K1 on, but it still reads open | Check K1's coil, and the wiring that reports its position |
| 402 | Heater contactor (K1) did not open | The controller switched K1 off, but it still reads closed | **Switch off at the disconnect.** K1's contacts may be welded shut, or the wiring that reports its position is faulty |
| 403 | Main contactor (K2) did not open when tripped | The controller tripped K2, but it still reads closed | **Switch off at the disconnect.** K2's contacts may be welded shut, or its trip circuit or position wiring is faulty |

## Saved data

| Code | Message | What it means | What to check |
|---|---|---|---|
| 501 | Saved safety data unreadable: an earlier fault may have been lost | The controller couldn't read its record of past faults when it started | Check the furnace for signs of a problem before clearing it. Calibrate the current sensor again if it shows as uncalibrated |

## Front panel

These appear a few seconds after the controller starts, if a button was already pressed and hasn't been let go.

| Code | Message | What it means | What to check |
|---|---|---|---|
| 601 | START button stuck on the front panel | START has read as pressed ever since the controller started | Check that nothing is pressing it. Then look for a jammed button or a shorted wire |
| 602 | STOP button stuck on the front panel | The same, for STOP. The STOP button may not work, so use OFF or the E-stop if you need to | The same, for STOP |
| 603 | Knob stuck pressed on the front panel | The same, for the knob. The panel's menu can't be used until it's free | The same, for the knob |

## Reading the message

A message can include when the fault happened and the readings at that moment:

> 301 SSR stuck on: current while commanded off (power self-test step 3, kiln 24.8 °C, case 21.0 °C, 11.8 A)

If a second fault followed, it's added at the end, for example "; then 403 K2 did not open when tripped". Fix both.
