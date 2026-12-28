# Hardware simulator

A second ESP32 that pretends to be the furnace, so the real controller can be tested on a bench with no mains voltage. It stands in for K1, K2, the SSR, the elements, both thermocouple chips, the current transformer, the lid switch, the watchdog and its latch, and the furnace's buttons.

You control it from a text console: set a temperature, break a part, open the lid, or press ON, and watch what the controller does. The furnace behind it is [FurnaceBench](../lib/FurnaceBench/), the same one the PC simulator uses.

**Status:** it builds, its logic has unit tests, and it starts in an emulator, where the console works. The emulator's timer can't keep up with the current signal, so that was only checked 100 times slower. It hasn't been run on a real ESP32 yet, so do the [first checks](#first-checks) before trusting it.

> **Never connect either ESP32 to the furnace's mains wiring while using this.** With the simulator attached, the controller switches its outputs as if the furnace were real.

## What you need

- An original ESP32 board, such as one with an ESP32-WROOM-32. The current signal comes from its DAC. An S3 has no DAC, but could make the signal with fast PWM and a small filter, which would need changes here. The C3 and C6 have only one usable SPI port, and two thermocouple chips need two
- Series resistors: 1 kΩ for each signal wire. They protect both boards if a pin is set up wrongly, or if only one board has power

## Build and flash

```bash
. /opt/esp/idf/export.sh
cd firmware/hardware-simulator
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

It must be ESP-IDF v5.5.7. The console runs at 115200 baud over the board's USB port.

## Wiring

Connect the two boards' grounds first. The `wiring` command shows this table with each wire's level now.

| Signal | Direction | Simulator GPIO | Main ESP32 GPIO | High means |
|---|---|---|---|---|
| SSR | from main | 32 | 25 | on |
| K1 coil | from main | 33 | 26 | on |
| K2 trip relay | from main | 27 | 32 | enabled |
| Watchdog pulse | from main | 26 | 27 | counts falling edges |
| MAX31855 clock | from main | 18 | 18 | |
| Kiln chip select | from main | 19 | 5 | not selected |
| Case chip select | from main | 21 | 17 | not selected |
| Kiln chip data | to main | 22 | 19 | |
| Case chip data | to main | 23 | 19 | |
| Element current | to main | 25 | 35 | |
| K1 feedback | to main | 4 | 34 | closed |
| K2 feedback | to main | 13 | 39 | closed |
| Watchdog latch | to main | 14 | 36 | tripped |
| Lid switch | to main | 16 | 33 | closed |
| Reset | to main | 17 | EN | running |

Fit the external pull-downs on the main ESP32's feedback and lid inputs, as on the real furnace. Then a loose wire reads as open here too.

The main ESP32's pins are the placeholders in [control-architecture.md](../docs/control-architecture.md). If they change, only the wires and the "Main pin" text in `main.cpp` need to follow.

### The thermocouple data line

The real furnace needs nothing special here: a MAX31855 lets go of the data wire while its chip select is off, so two can share it.

The simulator is an ESP32 pretending to be both chips, on two pins. Whether those pins let go in the same way isn't confirmed. Join both to the main ESP32's GPIO 19, each through its own 1 kΩ resistor, which keeps it harmless if they don't. Then check:

1. Run `kiln hold 500` and `case 40`
2. If the main ESP32 reads 500°C and 40°C steadily, nothing more is needed
3. If the readings are wrong or jump about, put a 74HC125 buffer between them, powered from 3.3 V:

| 74HC125 pin | Connect to |
|---|---|
| 1OE | Kiln chip select |
| 1A | Simulator GPIO 22 |
| 1Y | Main GPIO 19 |
| 2OE | Case chip select |
| 2A | Simulator GPIO 23 |
| 2Y | Main GPIO 19 |
| VCC / GND | 3.3 V / ground. Tie the unused gates' inputs and OE to 3.3 V |

Start with a clock of 1 MHz or less. An ESP32 answers more slowly than a real MAX31855.

### Debugging the main ESP32 with JTAG

GPIO 12 to 15 on the main ESP32 are free for a JTAG adapter: TDI 12, TCK 13, TMS 14, TDO 15.

Stopping in the debugger also stops the watchdog pulses, and the simulated watchdog then trips K2. Use `watchdog off` first.

## Commands

| Command | What it does |
|---|---|
| `status` | What the controller is doing and what it's being told: SSR duty and last pulse, K1, K2, watchdog pulses, sensor reads, temperatures, and current |
| `watch on` / `all` / `off` | Show every change as it happens. `on` leaves out the individual SSR switches, as there can be 20 a second |
| `kiln 500` | Put the kiln at 500°C and let it carry on from there |
| `kiln hold 500` / `kiln auto` | Keep it there whatever the heater does / let it go |
| `case 80` / `case auto` | Hold the case at 80°C / let it follow the kiln |
| `sensor kiln open` | Break a thermocouple or its chip. `kiln` or `case`, then `ok`, `open`, `gnd`, `vcc`, `dead`, or `missing` |
| `fault` | List the parts that can break |
| `fault ssr-stuck-on on` / `off` | Break or repair one |
| `set` | List the furnace's settings, such as room temperature, line voltage, element wear, and how long the SSR, K1, and K2 take to switch |
| `set speed 20` | Change one. This one makes the kiln heat and cool 20 times faster |
| `lid open` / `closed` | |
| `button on` / `off` / `reset` | Press a furnace button |
| `estop pressed` / `released` | |
| `thermal open` / `closed` | The case's thermal switch |
| `watchdog off` / `on` / `5` | Switch the watchdog off, on, or set its timeout in seconds |
| `power off` / `on` | Cut the controller's power, by holding it in reset |
| `normal` | Undo every fault, setting, and held temperature. The watchdog keeps its setting |
| `wiring` | Show each wire and its level now |

`status` warns if K1 moved while the SSR was on. The controller should always switch the SSR off first, so that the contactor never breaks the current. Opening the lid doesn't count, because the lid switch cuts K1 by itself.

### A first run

```
watch on
button on          K2 closes, if the controller has enabled it
                   Start a profile from the web page
status
fault element on   The controller should report fault 302
normal
```

## The current signal

GPIO 25 gives a 50 or 60 Hz wave around 1.65 V, as a current transformer and burden resistor would. It switches where the wave crosses zero, like a zero-crossing SSR.

**The size is a placeholder**, because the current transformer isn't chosen yet: 18 mV per amp, from a 1000:1 transformer and an 18 Ω resistor. Once it's chosen, use `set ct` and `set ct-middle`.

- **Past the sensor's range:** `set ct 100` flattens the tops of the wave, as too much current would. The pin can't go above 3.3 V, so it can't harm the input
- **A failed bias:** `set ct-middle 0.5` should give fault 305
- **Steps:** the DAC has 256 levels of 13 mV each, or about 0.7 A at 18 mV per amp. Readings of a few amps are rough

## How it differs from real parts

- Contactors take their whole delay and then switch at once. Real contacts bounce
- A sensor read returns the temperature from just after the read before it. At 10 reads a second that's 0.1 s old, but after a long gap, the first read is out of date
- Holding the main ESP32 in reset stands in for cutting its power. Its memory that survives a reset isn't cleared
- If the simulator itself loses power or restarts, K2 opens and the kiln starts again from room temperature

## First checks

Do these on the real boards before relying on it. Nothing here has been measured yet.

1. **On its own:** run `status`. Look at GPIO 25 with a scope, using `fault ssr-stuck-on on`, `fault k1-stuck-closed on`, and `fault k2-stuck-closed on`. It should be a clean 60 Hz wave of 0.76 V each way
2. **Watch line:** connect GPIO 26 to 3.3 V and then ground a few times, and check that `status` counts the pulses
3. **With the controller:** run `wiring`, and switch each output to check that every wire is in the right place
4. **Data line:** the check in [The thermocouple data line](#the-thermocouple-data-line)
