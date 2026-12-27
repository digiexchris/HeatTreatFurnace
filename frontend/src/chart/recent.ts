// Readings that only the System page shows, kept from when this page was opened

import type { FurnaceState } from '../types/state.js';
import { getNowSeconds } from './dashboard.js';

const HOUR = 3600;
const SPACING = 10; // Seconds

/** The SSR's average over one or more windows */
export interface Pulses {
  end: number; // Unix seconds
  length: number;
  on: number; // Seconds within that
  current: number; // Amps while on
}

export const pulses: Pulses[] = [];
export const boardTemps: [number, number][] = [];

let lastReport = 0;

/** Remove what's too old, or after the furnace's clock jumped back */
function trim<T>(list: T[], time: (item: T) => number, now: number, keep: number) {
  while (list.length && (now - time(list[0]) > keep || time(list[0]) > now)) list.shift();
}

export function recordRecent(state: FurnaceState) {
  const now = getNowSeconds();
  if (state.ssr_report_number && state.ssr_report_number !== lastReport) {
    pulses.push({ end: now, length: state.ssr_report_ms / 1000, on: state.ssr_on_ms / 1000, current: state.ssr_on_current });
  }
  lastReport = state.ssr_report_number;
  if (!boardTemps.length || now - boardTemps[boardTemps.length - 1][0] >= SPACING) boardTemps.push([now, state.board_temp]);
  // A window can be longer than the minute shown
  trim(pulses, p => p.end - p.length, now, HOUR);
  trim(boardTemps, p => p[0], now, HOUR);
}
