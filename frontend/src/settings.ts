// Every preference, in plain words. The furnace has the same names and limits in Settings/Preferences.cpp

import { WIKI } from './utils.js';

/** Temperatures and differences are in °C here, and shown in the user's unit */
export type SettingKind = 'text' | 'password' | 'switch' | 'choice' | 'number' | 'temperature' | 'difference';

export interface Setting {
  name: string;
  /** Written for a furnace, without the unit of a temperature */
  label: string;
  help: string;
  kind: SettingKind;
  /** In the furnace's own numbers. For text, the most characters */
  min?: number;
  max?: number;
  isWhole?: boolean;
  /** 0 is allowed too, though it's below the minimum */
  zeroIsOff?: boolean;
  canBeEmpty?: boolean;
  /** How many of the furnace's units make one of the page's */
  scale?: number;
  choices?: string[];
  examples?: string[];
  link?: { text: string; url: string };
}

export interface SettingGroup {
  title: string;
  note?: string;
  settings: Setting[];
}

const number = (name: string, label: string, min: number, max: number, help: string, more: Partial<Setting> = {}): Setting =>
  ({ name, label, help, kind: 'number', min, max, ...more });
const whole = (name: string, label: string, min: number, max: number, help: string, more: Partial<Setting> = {}): Setting =>
  number(name, label, min, max, help, { isWhole: true, ...more });
const text = (name: string, label: string, max: number, help: string, more: Partial<Setting> = {}): Setting =>
  ({ name, label, help, kind: 'text', max, ...more });
const onOff = (name: string, label: string, help: string): Setting => ({ name, label, help, kind: 'switch', min: 0, max: 1, isWhole: true });

const NO_LIMIT = 1e9;
const LONGEST_TEXT = 64;

/** The furnace's and the case's have the same settings */
const thermocouple = (prefix: string, owner: string, typeNote: string): Setting[] => [
  { name: `${prefix}_Sensor_Chip`, label: `${owner} thermocouple chip`, kind: 'choice', min: 0, max: 1, isWhole: true, choices: ['MAX31855', 'MAX31856'], help: 'Printed on the small chip of the thermocouple board. The two sensors can use different ones.' },
  { name: `${prefix}_Sensor_Type`, label: `${owner} thermocouple type`, kind: 'choice', min: 0, max: 7, isWhole: true, choices: ['K', 'J', 'N', 'R', 'S', 'T', 'E', 'B'], help: 'Each type has its own voltage curve, so the wrong one gives a wrong temperature. A MAX31855 is made for one type, shown by the letter after its name: a MAX31855K needs type K. A MAX31856 works with any of these.' + typeNote },
  number(`${prefix}_Sensor_Offset`, `Correction added to the ${owner.toLowerCase()} temperature`, -25, 25, 'Use this if a thermometer you trust reads differently. If it shows 5 more than this page, enter 5.', { kind: 'difference' }),
  { name: `${prefix}_Sensor_Averaging`, label: `Measurements to average for each ${owner.toLowerCase()} reading`, kind: 'choice', min: 0, max: 2, isWhole: true, choices: ['1', '2', '4'], help: 'More gives a steadier reading that reacts slightly later. Only the MAX31856 can do this.' },
  whole(`${prefix}_Sensor_Error_Count`, `Bad ${owner.toLowerCase()} readings that make a fault`, 1, 16, 'A reading is bad when the chip reports a broken or shorted thermocouple, or sends nonsense. This many within the time below is a fault. One bad reading is usually electrical noise.'),
  whole(`${prefix}_Sensor_Error_Window`, `Seconds to count bad ${owner.toLowerCase()} readings over`, 1, 600, 'Bad readings further apart than this are not counted together.'),
];

export const SETTING_GROUPS: SettingGroup[] = [
  {
    title: 'General',
    settings: [
      { name: 'Equipment_Type', label: 'Equipment type', kind: 'choice', min: 0, max: 2, isWhole: true, choices: ['Furnace', 'Kiln', 'Oven'], help: 'What this page calls your equipment. It only changes the words, not how anything works.' },
      number('Supply_Voltage', 'Line voltage, in volts', 1, 500, "Used to work out power and energy. Leave it empty if you don't know it, and the page leaves out kW and kWh. Common values are 120, 208, 230, 240, and 480. Measure it with a meter for an accurate figure.", { canBeEmpty: true, examples: ['120', '208', '230', '240', '480'] }),
      onOff('Drift_Reminder', 'Remind me to recalibrate the current sensor', 'Elements draw less current as they wear. The page tells you once the current has changed by 10% since calibration, and 5 runs in a row agree. It never stops a run.'),
      onOff('Lid_Switch_Fitted', 'Lid switch fitted', 'With a lid switch, opening the lid pauses the heat. Turn this off only if your equipment has no lid switch: an open lid then never stops the heat.'),
      whole('Lid_Open_Limit', 'Minutes the lid can stay open during a run', 1, 120, 'Opening the lid pauses heating, and closing it carries on by itself. After this long, the run stops instead, as if you had pressed Stop, and needs Start again.'),
      number('Profile_Wait', "Wait for the furnace when it's behind or ahead by", 3, 500, "The profile's clock stops until the furnace is this close to its target. 0 turns waiting off, so a hold can count down before the furnace is hot enough. A profile can have its own value.", { kind: 'difference', zeroIsOff: true }),
    ],
  },
  {
    title: 'Front panel',
    settings: [
      whole('Panel_Timeout', 'Seconds before the panel goes back to its main screen', 5, 600, 'Counts from the last time a button or the knob was used. Anything you were choosing is dropped, and a run carries on as it was.'),
      { name: 'Panel_Unit', label: 'Temperature unit on the panel', kind: 'choice', min: 0, max: 1, isWhole: true, choices: ['°C', '°F'], help: "Only for the screen on the furnace. This page's unit is chosen at the top of the page." },
    ],
  },
  {
    title: 'Runs and logs',
    settings: [
      whole('LOG_Window', 'Seconds between rows in a run log', 0, 3600, 'A shorter time gives more detail and larger logs. 0 turns run logs off.'),
      whole('LOG_Files_Limit', 'Run logs to keep', 1, 60, 'The oldest log is deleted when there are more than this, or when storage is nearly full.'),
      whole('Run_Save_Interval', "Seconds between saves of a run's place", 10, 3600, 'After a power cut, a run can resume from the last place saved. A shorter time loses less of the run.'),
    ],
  },
  {
    title: 'Network',
    settings: [
      { name: 'WiFi_Mode', label: 'Wi-Fi', kind: 'choice', min: 0, max: 3, isWhole: true, choices: ['Off', 'Join a network, or make one if that fails', 'Join a network', 'Make a network'], help: 'When the controller makes its own network, connect your phone or computer to that network to open this page.' },
      text('WiFi_SSID', 'Wi-Fi network name', 32, 'The network to join. Capital letters matter.'),
      { name: 'WiFi_Password', label: 'Wi-Fi password', kind: 'password', max: LONGEST_TEXT, help: 'The saved password is never shown. Leave this empty to keep it.' },
      whole('WiFi_Retry_cnt', 'Seconds to keep trying to join', 0, 3600, '0 never gives up.'),
      text('Auth_Username', 'User name for this page', LONGEST_TEXT, 'Asked for when signing in to the controller.'),
      { name: 'Auth_Password', label: 'Password for this page', kind: 'password', max: LONGEST_TEXT, help: 'The saved password is never shown. Leave this empty to keep it. Set one before using the controller on a network.' },
      text('NTP_Server1', 'Time server', LONGEST_TEXT, 'Where the controller gets the time, if its network has internet.'),
      text('NTP_Server2', 'Second time server', LONGEST_TEXT, "Used if the first one doesn't answer."),
      text('NTP_Server3', 'Third time server', LONGEST_TEXT, "Used if the first two don't answer."),
    ],
  },
  {
    title: 'Advanced: temperature control (PID)',
    note: 'The gains are always per °C, even while the page shows °F.',
    settings: [
      number('PID_Kp', 'Proportional gain (Kp)', 0, NO_LIMIT, 'Percent power added for each °C below the target. Higher reacts harder, but can overshoot or swing up and down.'),
      number('PID_Ki', 'Integral gain (Ki)', 0, NO_LIMIT, 'Slowly adds power while the furnace stays below its target, to remove a small constant error. Too high causes overshoot.'),
      number('PID_Kd', 'Derivative gain (Kd)', 0, NO_LIMIT, 'Reduces power as the temperature rises quickly, to limit overshoot. Too high makes the power jumpy.'),
      number('PID_Integral_Limit', 'Integral limit', 0, NO_LIMIT, 'Stops the integral part building up during a long climb, which would cause overshoot.'),
      number('PID_Temp_Threshold', "Use full power when it's colder than the target by", 1, 500, 'Further below the target than this, the furnace heats at full power. Further above, it gets no heat. In between, the PID takes over. 0 turns this off, so the PID always controls the power.', { kind: 'difference', zeroIsOff: true }),
      number('PID_Band_Margin', 'Extra allowed before leaving either range', 0, 50, 'Stops the profile wait and the full power setting switching on and off when the temperature is right at the edge.', { kind: 'difference' }),
      number('Low_Temp_Threshold', 'Limit the power below', 0, 1200, 'Heating gently at first protects the elements and lets moisture escape. The next setting is the limit.', { kind: 'temperature' }),
      number('Low_Temp_Max_Power', 'Most power while that cool, in percent', 1, 100, 'Applies below the temperature above, to profiles and to a held temperature. 100 means no limit.'),
      number('PID_Window', 'PID window, in seconds', 1, 3600000, 'The heat switches on once in each window, for part of it. At 40% power and a 1 second window, it is on for 0.4 seconds and off for 0.6. A window that is too short makes power less precise. One that is too long lets the elements cool and reheat in every window, which shortens their life, thin wire most of all. Any length is allowed, because heaters differ: infrared heaters may suit a longer one. Mains power flows one way, then the other, 60 times a second (50 in some countries). The controller always switches the heat on for complete back-and-forth cycles, so the two directions stay balanced and the current reading stays accurate.', { isWhole: true, scale: 1000, link: { text: 'Choosing a PID window', url: `${WIKI}/PID-Window` } }),
      whole('SSR_Switch_Time', 'SSR switching time, in milliseconds', 0, 2000, "The longest turn-on or turn-off time in your SSR's datasheet. If it says one cycle, enter 17 for 60 Hz or 20 for 50 Hz. If you get SSR or current faults on good hardware, make it longer."),
    ],
  },
  { title: 'Advanced: furnace thermocouple', settings: thermocouple('Main', 'Furnace', " Type B is only for very hot work. It can't measure a cold furnace, and shows the same low temperature until it's warm enough, so start profiles above that.") },
  { title: 'Advanced: case thermocouple', settings: thermocouple('Case', 'Case', " Type B can't be used here, because it can't measure temperatures this low.") },
  {
    title: 'Advanced: safety',
    settings: [
      number('MAX_Temperature', 'Highest furnace temperature allowed', 50, 1200, "Above this is a fault, which switches the heat off. Profiles and held temperatures can't go above it either. Use the lowest limit among your elements, insulation, and thermocouple.", { kind: 'temperature' }),
      number('MIN_Temperature', 'Lowest furnace temperature allowed', -40, 100, 'Below this is a fault. It catches a thermocouple that is wired backwards, which reads lower as the furnace heats. Set it below the coldest your building gets.', { kind: 'temperature' }),
      number('MAX_Housing_Temperature', 'Highest case temperature allowed', 30, 85, 'A hotter case is a fault, which switches the heat off.', { kind: 'temperature' }),
      whole('Thermal_Runaway', 'Minutes at full power without a rise before a fault', 0, 240, "This catches a thermocouple that has slipped out. At lower power it allows more time. 0 turns the check off."),
      number('Sensor_Stale_Time', 'Oldest temperature reading allowed, in seconds', 500, 10000, "If the temperature hasn't been read for this long, it is a fault.", { isWhole: true, scale: 1000 }),
      whole('Alarm_Timeout', 'Seconds to sound the alarm after a fault', 0, 3600, '0 turns the alarm off.'),
    ],
  },
  {
    title: 'Advanced: power circuit',
    note: 'Set the currents from measurements of your own elements.',
    settings: [
      whole('Contactor_Settle_Time', 'Contactor settling time, in milliseconds', 50, 5000, 'How long to wait after switching a contactor before checking it. It must be longer than the closing and opening times in its datasheet, plus those of any small relay that drives its coil.'),
      number('Current_Off_Threshold', 'Most current while the heat is off, in amps', 0.1, 100, 'More than this while the heat is off means the SSR or the heater contactor (K1) is stuck on. It must be below the lowest current while on.'),
      number('Current_Min', 'Lowest current while the heat is on, in amps', 0.1, 200, 'Less than this means a failed element, an open circuit, or an SSR that is stuck off.'),
      number('Current_Max', 'Highest current while the heat is on, in amps', 1, 200, 'More than this is a fault straight away. Set it above the normal current, but below what your wiring and SSR can carry.'),
      number('Current_Tolerance', 'Change in current allowed, in percent', 5, 90, 'Used once the current sensor is calibrated. A current further than this from normal is a fault, such as when one of several elements fails.'),
      { name: 'Mains_Filter', label: 'Mains frequency', kind: 'choice', min: 0, max: 1, isWhole: true, choices: ['60 Hz', '50 Hz'], help: 'North America uses 60 Hz, and Europe 50 Hz. A MAX31856 uses this to filter out electrical noise. A MAX31855 ignores it.' },
      whole('SSR_Check_Fail_Limit', 'Failed SSR checks that make a fault', 1, 20, 'The controller checks that current flows when the SSR is on, and stops when it is off. This many failures in a row is a fault.'),
    ],
  },
  {
    title: 'Advanced: diagnostics',
    settings: [
      onOff('DBG_Serial', 'Send the debug log to the USB port', 'Useful when a computer is plugged in to the controller.'),
      onOff('DBG_Syslog', 'Send the debug log to a log server', 'Uses the standard syslog format.'),
      text('DBG_Syslog_Srv', 'Log server', LONGEST_TEXT, 'The name or address of the log server.'),
      whole('DBG_Syslog_Port', 'Log server port', 1, 65535, 'Usually 514.'),
      onOff('HTTP_Local_JS', "Load this page's scripts from the controller", 'Keep this on if the controller has no internet.'),
    ],
  },
];

const HALF_CYCLE_MS = 10;
const PULSES_PER_WINDOW = 5;
const LONGEST_WINDOW = 1000;

/** The PID window to recommend, in milliseconds. It's never enforced */
export function getWindowRange(switchTime: number): { min: number; max: number } {
  const min = Math.max(HALF_CYCLE_MS, switchTime) * PULSES_PER_WINDOW;
  return { min, max: Math.max(min, LONGEST_WINDOW) };
}
