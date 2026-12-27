# Profile file format

> Draft. `start_temp` works now, in °C. Uploading and downloading profiles, and `unit` and `wait_within`, are planned but not in the controller yet.

You don't need this to use the furnace: the profile editor writes these files for you. Use it if you write profiles by hand or with another program, or if an upload was refused.

This page says "furnace" for the furnace, kiln, or oven.

## Example

```json
{
  "description": "Preheat, then harden",
  "unit": "C",
  "start_temp": 20,
  "wait_within": 10,
  "segments": [
    {
      "target": 650,
      "ramp_time": { "hours": 1, "minutes": 30, "seconds": 0 },
      "dwell_time": { "hours": 0, "minutes": 30, "seconds": 0 }
    },
    {
      "target": 850,
      "ramp_time": { "hours": 0, "minutes": 45, "seconds": 0 },
      "dwell_time": { "hours": 0, "minutes": 40, "seconds": 0 }
    }
  ]
}
```

This starts from 20°C, heats to 650°C over 1 h 30 min and holds for 30 minutes, then heats to 850°C over 45 minutes and holds for 40 minutes.

## °C or °F

`"unit"` says which unit the temperatures in this file use: `"C"` or `"F"`. It applies to every `target`, `start_temp`, and `wait_within`. It doesn't have to match the unit on your screen; the page converts it for you.

A file without a unit is refused, because a number like 500 could be either. Check the temperatures in the editor before you press Save Profile.

## The whole profile

| Name | Needed? | What it is |
|---|---|---|
| `segments` | yes | The steps, in order. From 1 to 32 |
| `unit` | yes | `"C"` or `"F"` |
| `description` | no | Your own notes, up to 1,024 characters |
| `start_temp` | no | Where step 1 starts from. The furnace goes here first, as fast as it can, before the profile's clock runs. From 20°C (68°F) up to your maximum. 20°C if you leave it out |
| `wait_within` | no | How close the furnace must be to its target before the profile's clock runs, in degrees. At least 3°C (5.4°F), or 0 to never wait. Leave it out to use the setting in Preferences |

The profile's name is the file's name without `.json`. It can have up to 59 letters, digits, spaces, and `.` `_` `-`.

## Each step

| Name | Needed? | What it is |
|---|---|---|
| `target` | yes | The temperature to reach, from 20°C (68°F) up to your maximum in Preferences (1200°C or 2192°F unless you've changed it) |
| `ramp_time` | yes | How long to take getting there. All zeros means as fast as possible |
| `dwell_time` | yes | How long to stay there. All zeros means move on at once |

A time has `hours`, `minutes`, and `seconds`. Use whole numbers. You can leave out any that are zero. Each time can be up to 1,000 hours.

A step cools the furnace if its target is lower than the one before. The furnace can only cool by itself, so a cooling step may take longer than you ask for.

## If an upload is refused

| Problem | What to do |
|---|---|
| Not valid JSON | Look for a missing or extra comma, quote mark, or bracket. A free online JSON checker will show the line |
| An unknown setting | Check the spelling. Names must match this page exactly, in lower case |
| No unit | Add `"unit": "C"` or `"unit": "F"` near the top |
| A target outside your limits | Check that `unit` is right, then change the target, or change the limit in Preferences |
| More than 32 steps, or larger than 10 KB | Split it into two profiles |
