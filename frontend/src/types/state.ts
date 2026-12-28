import type { Step } from '../profile.js';

// Application state types

export type FurnaceModeCode =
  | 0 // OFF
  | 1 // FAULT
  | 2 // PROFILE
  | 3; // MANUAL

export type ProfileSubStateCode =
  | 0 // NONE
  | 1 // LOADED
  | 2 // RUNNING
  | 3 // STOPPED
  | 4 // COMPLETED
  | 5 // CHECKING
  | 6; // PAUSED

export type ManualSubStateCode =
  | 0 // OFF
  | 1 // ON
  | 2 // CHECKING
  | 3; // PAUSED

/** The last run of a profile that is over */
export interface LastRunInfo {
  seconds: number;
  energyKwh: number | null; // Unknown without a line voltage and a calibrated current sensor
  endMs: number; // 0 if unknown
  isEdited: boolean;
}

export interface FurnaceState {
  mode: FurnaceModeCode;
  profile_state: ProfileSubStateCode;
  manual_state: ManualSubStateCode;
  profile_name: string | null;
  kiln_temp: number;
  set_temp: number;
  board_temp: number;
  case_temp: number;
  heat_percent: number;
  temp_change: number;
  step: string;
  prog_start: string | null;
  prog_end: string | null;
  curr_time: string;
  time_source: number; // What told the furnace the time: 0 nothing, 1 a browser, 2 the internet
  simulated_internet: boolean;
  error_message: string | null;
  allowed_commands: number;
  waiting_for_temperature: boolean;
  heater_contactor_closed: boolean;
  main_contactor_closed: boolean;
  element_current: number;
  current_calibrated: boolean;
  learning_current: boolean;
  ageing_percent: number;
  drift_percent: number;
  simulated_faults: number;
  simulated_conditions: number[];
  self_test_step: number;
  energy_kwh: number;
  is_restored: boolean;
  restored_kiln_temp: number;
  place_s: number;
  stopped_place_s: number | null;
  start_ms: number; // Of the run or hold, 0 if unknown
  run_time_s: number;
  run_waiting_s: number;
  hold_time_s: number;
  run_ended: boolean;
  voltage_known: boolean;
  power_kw: number;
  last_run: LastRunInfo | null;
  profile_length_s: number;
  place_segment: number;
  lid_open: boolean;
  pause_left_s: number;
  lid_timed_out: boolean;
  lid_switch_fitted: boolean;
  fault_code: number;
  equipment: number; // As in setEquipment
  last_fault_code: number; // Since startup, even if cleared
  // The SSR's latest whole windows. The number changes with each report
  ssr_report_number: number;
  ssr_report_ms: number;
  ssr_on_ms: number;
  ssr_on_current: number;
}

// Bits of allowed_commands
export const Allowed = {
  Load: 1,
  Unload: 2,
  Start: 4,
  SetTemp: 8,
  Stop: 16,
  ModeOff: 32,
  ModeProfile: 64,
  ModeManual: 128,
  ClearFault: 256,
  CalibrateCurrent: 512,
  Configure: 1024,
  Jump: 2048,
  LearnCurrent: 4096,
} as const;

// In the order of the SimulatedFault enum. Give them to say()
export const SIMULATED_FAULTS = [
  'Furnace thermocouple failed',
  'Case thermocouple failed',
  'Case overheated',
  'SSR stuck on',
  'Heater contactor (K1) stuck closed',
  'Main contactor (K2) stuck closed',
  'Element failed',
  'Furnace thermocouple out of place',
  'Lid switch chattering',
  'Lid switch disconnected',
  'Lid switch contacts disagree',
  'START button stuck since startup',
];

// In the order of the SimulatedCondition enum
export const SIMULATED_CONDITIONS = [
  { name: 'Room temperature', unit: 'temperature' },
  { name: 'Line voltage', unit: '% of normal' },
  { name: 'Element wear', unit: '% less current' },
  { name: 'Heater power', unit: '% of normal' },
  { name: 'Heat needed to warm up', unit: '% of normal' },
  { name: 'SSR switching time', unit: 'ms' },
  { name: 'K1 switching time', unit: 'ms' },
  { name: 'K2 switching time', unit: 'ms' },
] as const;

export interface ProfileCurve {
  name: string;
  durationMinutes: number;
  times: number[];
  temps: number[];
  segments: Step[];
}

/** One entry in each list per point, oldest first */
export interface ChartData {
  timestamps: number[]; // Unix seconds
  joins: number[]; // Times when recording began again after a restart, and how long the furnace was off is unknown
  kilnTemps: number[];
  targets: (number | null)[];
  caseTemps: number[];
  powers: number[]; // Average since the point before, in percent
  currents: number[]; // The same, in amps
  places: (number | null)[]; // Seconds into the profile, if a run was in progress
  waiting: boolean[];
  lidOpen: boolean[];
}

export type PreferencesMap = Record<string, string>;

export interface StateMessage {
  type: 'state';
  data: FurnaceState;
}

export interface GenericMessage {
  type: string;
  data?: unknown;
}

export type IncomingMessage = StateMessage | GenericMessage;

const PROFILE_STATE_NAMES = ['No profile', 'Ready', 'Running', 'Stopped', 'Finished', 'Self-test', 'Paused'];
const MANUAL_STATE_NAMES = ['Ready', 'Holding', 'Self-test', 'Paused'];

export function isPaused(state: FurnaceState): boolean {
  return (state.mode === 2 && state.profile_state === 6) || (state.mode === 3 && state.manual_state === 3);
}

/** Heating, testing before it, or paused in the middle of it */
export function isActive(state: FurnaceState): boolean {
  return (state.mode === 2 && [2, 5, 6].includes(state.profile_state)) || (state.mode === 3 && state.manual_state !== 0);
}

export function formatModeStatus(state: FurnaceState): string {
  switch (state.mode) {
    case 0: return 'Off';
    case 1: return state.fault_code ? `Fault ${state.fault_code}` : 'Fault';
    case 2: return PROFILE_STATE_NAMES[state.profile_state] ?? '--';
    case 3: return MANUAL_STATE_NAMES[state.manual_state] ?? '--';
    default: return '--';
  }
}

export function statusIcon(state: FurnaceState): string {
  if (state.mode === 1) return 'warn';
  if (isPaused(state)) return 'pause';
  if (isActive(state)) return 'heat';
  if (state.mode === 2 && state.profile_state === 3) return 'pause';
  return state.mode === 0 ? 'off' : 'ok';
}
