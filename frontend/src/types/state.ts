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

export interface FurnaceState {
  mode: FurnaceModeCode;
  profile_state: ProfileSubStateCode;
  manual_state: ManualSubStateCode;
  profile_name: string | null;
  kiln_temp: number;
  set_temp: number;
  env_temp: number;
  case_temp: number;
  heat_percent: number;
  temp_change: number;
  step: string;
  prog_start: string | null;
  prog_end: string | null;
  curr_time: string;
  error_message: string | null;
  allowed_commands: number;
  waiting_for_temperature: boolean;
  heater_contactor_closed: boolean;
  main_contactor_closed: boolean;
  element_current: number;
  current_calibrated: boolean;
  simulated_faults: number;
  self_test_step: number;
  energy_kwh: number;
  is_restored: boolean;
  restored_kiln_temp: number;
  place_s: number;
  profile_length_s: number;
  place_segment: number;
  lid_open: boolean;
  pause_left_s: number;
  lid_timed_out: boolean;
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
} as const;

// In the order of the SimulatedFault enum
export const SIMULATED_FAULTS = [
  'Kiln thermocouple failed',
  'Case thermocouple failed',
  'Case overheated',
  'SSR stuck on',
  'K1 stuck closed',
  'K2 stuck closed',
  'Element failed',
  'Kiln thermocouple out of place',
];

export interface EditorState {
  filename: string;
  isNew: boolean;
  savedContent: string;
}

export interface ChartMarker {
  x: number;
  type: string;
  value?: string | number;
}

export interface ProfileCurve {
  name: string;
  startTime: number | null;
  durationMinutes: number;
  times: number[];
  temps: number[];
}

export interface ChartData {
  timestamps: number[]; // Unix seconds
  kilnTemps: number[];
  setTemps: number[];
  envTemps: (number | null)[];
  caseTemps: number[];
  markers: ChartMarker[];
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

export const MODE_NAMES: Record<number, string> = {
  0: 'OFF',
  1: 'FAULT',
  2: 'PROFILE',
  3: 'MANUAL',
};

export const PROFILE_STATE_NAMES: Record<number, string> = {
  0: 'NONE',
  1: 'LOADED',
  2: 'RUNNING',
  3: 'STOPPED',
  4: 'COMPLETED',
  5: 'CHECKING',
  6: 'PAUSED',
};

export const MANUAL_STATE_NAMES: Record<number, string> = {
  0: 'OFF',
  1: 'ON',
  2: 'CHECKING',
  3: 'PAUSED',
};

export function formatModeStatus(state: FurnaceState): string {
  switch (state.mode) {
    case 0:
      return 'OFF';
    case 1:
      return 'FAULT';
    case 2:
      return `PROFILE: ${PROFILE_STATE_NAMES[state.profile_state] || 'UNKNOWN'}`;
    case 3:
      return `MANUAL: ${MANUAL_STATE_NAMES[state.manual_state] || 'UNKNOWN'}`;
    default:
      return 'UNKNOWN';
  }
}

export function isPaused(state: FurnaceState): boolean {
  return (state.mode === 2 && state.profile_state === 6) || (state.mode === 3 && state.manual_state === 3);
}

export function statusClass(state: FurnaceState): string {
  if (state.mode === 1) return 'error';
  if (isPaused(state)) return 'paused';
  if (state.mode === 2 && state.profile_state === 2) return 'running';
  return '';
}

