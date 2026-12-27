# Choosing a PID window

> Draft for the wiki. The settings described here aren't built yet, and the calculated figures haven't been measured on a real furnace.

The controller holds a temperature by switching the heat fully on and off. The **PID window** is the length of one on and off cycle. At 40% power with a 2 second window, the heat is on for 0.8 seconds and off for 1.2.

You'll find it in Preferences, under Advanced. **The default is 0.1 seconds.** The page recommends a range and warns you outside it, but accepts any length, because heaters differ.

## Quick guide

| Your equipment | Start with |
|---|---|
| Wire elements and an SSR | 0.1 seconds |
| Flickering lights are annoying at 0.1 seconds | try 0.5 to 1 second |
| A slow SSR | the shortest window the page recommends |
| Infrared or other unusual heaters | the heater maker's advice |

DC heaters aren't supported at present. The planned current sensor and the usual AC SSR don't work with DC.

## Too short, or too long

| | What happens |
|---|---|
| **Too short** | There are few steps in each window, so power is less precise. The controller makes up the difference over the next windows, so the average is still right |
| **Too long** | The elements cool and reheat in every window, which shortens their life. The controller is also slower to react |

The window makes little difference to the furnace's own temperature, because the furnace changes so slowly. By calculation, a furnace that heats at 10°C (18°F) a minute at full power ripples by about 0.04°C with a 1 second window, and by 2.5°C with a 60 second one.

**Flickering lights.** Switching a large heater can make lights on the same supply flicker. A different window doesn't stop it, but changes how fast they flicker. People notice it most at about 9 times a second, which is close to a 0.1 second window, so a longer one may be less annoying. The trade-off is that the elements cool and reheat more in each window, which can shorten their life. Up to about 1 second is a reasonable compromise.

## The shortest useful window

**Make the window at least 5 pulses long.** The shortest pulse an AC SSR can make is half a mains cycle, because it switches as the mains voltage crosses zero:

> Shortest pulse = 0.5 × (1 ÷ line frequency)

| Line frequency | Shortest pulse | 5 pulses |
|---|---|---|
| 60 Hz | 8.3 ms | 0.04 seconds |
| 50 Hz | 10 ms | 0.05 seconds |

If your SSR's datasheet gives a longer switching time, use that as the pulse instead. The page does this for you, from the SSR switching time you enter:

| SSR switching time | Shortest recommended window |
|---|---|
| 10 ms or less | 0.05 seconds |
| 20 ms (default) | 0.1 seconds |
| 100 ms | 0.5 seconds |

- "Random turn-on" SSRs switch on at once, but most still switch off only at a zero crossing.
- The controller uses pulses of at least one whole cycle, twice the shortest an SSR can make. The next section explains why. A 0.1 second window then has 6 steps at 60 Hz, or 5 at 50 Hz.
- You don't need to enter your line frequency.

### Why the controller uses whole cycles

Mains power flows one way, then the other, 60 times a second (50 in some countries). One trip each way is a cycle.

```
One whole cycle:     → ←          balanced
Two whole cycles:    → ← → ←      balanced
One and a half:      → ← →        one extra to the right
```

If every pulse ended with an extra half, more current would flow one way than the other. The current sensor only works when the two are balanced, so its readings could drift. The controller always switches the heat on for whole cycles, so they stay balanced. You don't need to set anything.

**Checking the SSR.** The controller checks that current flows when the SSR is on and stops when it's off. It needs a pulse of about 60 ms for that: the SSR's switching time, plus two mains cycles to measure. With a short window, it makes one longer pulse at least every 5 seconds, and takes the time back afterwards. If you get SSR or current faults on good hardware, enter a longer SSR switching time.

## The longest useful window

This depends on your elements, not your SSR. Each time an element cools and reheats, it shrinks and expands, and its protective oxide layer suffers.

**Watlow's life test.** Watlow ran identical cartridge heaters until they failed, changing only the switching device and its cycle time:

| Switched by | Cycle time | Life |
|---|---|---|
| SCR power controller | under 1 second | over 7,000 hours, still running |
| SSR | apparently 1 second | 4,000 hours |
| Mercury relay | 5 seconds | 450 hours |

Contactors with longer cycles did no better than the mercury relay. Watlow's conclusion: "any cycling over one second shortened the life of the heater significantly."

**Don't expect the same numbers from a furnace.** These were accelerated tests, by a company that sells SCR controllers, on heaters loaded to 110 W/in² (17 W/cm²). That's about ten times a typical furnace element. The direction should be the same, but the effect much smaller.

**How far an element's temperature swings in each window**, calculated for 50% power, which is the worst case:

| Wire | 0.1 s | 1 s | 2 s | 5 s | 10 s | 60 s |
|---|---|---|---|---|---|---|
| 1 mm | 0.3°C (0.5°F) | 3°C (5°F) | 6°C (11°F) | 15°C (27°F) | 30°C (54°F) | 180°C (324°F) |
| 2 mm | 0.2°C (0.3°F) | 1.5°C (3°F) | 3°C (5°F) | 8°C (14°F) | 15°C (27°F) | 90°C (162°F) |
| 3 mm | 0.1°C (0.2°F) | 1°C (2°F) | 2°C (4°F) | 5°C (9°F) | 10°C (18°F) | 60°C (108°F) |

Together with Watlow's test, this is why the page recommends no more than 1 second. Real swings at the longer windows are smaller than shown, because a hotter element also loses heat faster.

<details>
<summary>How the swing was calculated</summary>

- Heating rate = 4 × surface load ÷ (density × specific heat × wire diameter)
- Swing = heating rate × on share × off share × window
- Assumes iron-chromium-aluminium wire: 1.5 W/cm² surface load, 7.1 g/cm³, and 0.7 J/g·K. These are typical figures, not measurements
- 2 mm wire: 4 × 1.5 ÷ (7.1 × 0.7 × 0.2) = 6°C a second, so 6 × 0.5 × 0.5 × 2 s = 3°C

The furnace ripple uses the same formula: 10°C a minute × 0.5 × 0.5 × 1 s = 0.04°C.

</details>

## Sources

Found on December 27, 2026.

**Read directly**

- Watlow, SCR power controller brochure. The life test and chart are on page 4: <https://cdn11.bigcommerce.com/s-ca10qrhzok/content/documents/watlow-scr-controller.pdf>
  - The chart was read as text, not seen. The SSR's 1 second cycle, and which contactor result (125 or 390 hours) belongs to which cycle time, need checking against the picture
- Watlow, benefits of SCR control. Gives 7,000+ hours against 450 hours at 5 seconds: <http://www.i-marshall.co.kr/catalog/watlow/w_con02/html/scr_control.htm>
- Watlow, SCR power control education book. Explains element temperature swings: <http://www.i-marshall.co.kr/catalog/watlow/w_con02/acrobat_user_manuals/WE6E_16.pdf>
- Watlow, solid state relay datasheet. Page 1 recommends a cycle of a tenth of a second, and page 3 says under one second gives up to 20 times the life: <https://www.instrumart.com/assets/Watlow-SSR-Datasheet.pdf>
- Kanthal, resistance heating alloys handbook. Page 25 recommends steady control, such as thyristors, for element life. Page 54 says to use about 20% less surface load with on-off control. It gives no cycle time for wire elements: <https://www.kanthal.com/globalassets/kanthal-global/downloads/a-resistance-materials-handbook_kanthal-alloys_eng.pdf>
- Crouzet 100 A SSR, distributor's page. Maximum turn-on time 8.33 ms: <https://int.rsdelivers.com/product/crouzet/84137040/crouzet-solid-state-relay-100-a-load-panel-mount-v/5091275>

**Seen only in search results, so check before relying on them**

- United Automation LN3P100, 100 A three-phase SSR. Maximum turn-on and turn-off time of one cycle, which is where the 20 ms default comes from: <https://united-automation.com/wp-content/uploads/2025/01/LN3P100-datasheet-table.pdf>
- Watlow power switching catalog. A search summary quotes 1/2 to 1 second for an SSR with nichrome elements, but doesn't say which Watlow document it's from: <https://www.watlow.com/-/media/Documents/Catalogs/power-switching.ashx>
- Kanthal Globar silicon carbide elements. Keep the time base under 30 cycles, about 0.6 seconds at 50 Hz. It applies to silicon carbide rods, not wire: <https://prodshop.kanthal.com/globalassets/kanthal-global/downloads/silicon-carbide-heating-elements-globar-sd_b_eng_lr.pdf>
- Omega, controller operation. Mechanical relays are usual for cycles over 10 seconds: <https://es.omega.com/temperature/Z/controlleroperation.html>
- Industrial Monitor Direct, a blog. Suggests at least 2 to 10 seconds for an SSR, longer than the element makers advise: <https://industrialmonitordirect.com/blogs/knowledgebase/pid-control-with-digital-output-for-ssr-heater-applications>

**From general knowledge, with no source looked up yet:** how flicker depends on the switching rate, and that uneven half cycles upset current transformers.

**Not found:** a published test of window length against furnace temperature stability. The project plans to test this in its simulator and on a real furnace, which will settle the default. Element life takes thousands of hours to test, so that part rests on Watlow's results.
