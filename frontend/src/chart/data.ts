// The temperature history behind the dashboard chart

import type { ChartData, FurnaceState } from '../types/state.js';
import type { DecodedHistoryPoint } from '../flatbuffers.js';

/** Live points arrive twice a second. Keeping them all would push out the day before within hours */
const SPACING = 10;
export const MAX_POINTS = 10000; // At least 24 hours, as points can be slightly closer

export interface ChartPoint {
  time: number; // Unix seconds
  kiln: number;
  target: number | null;
  case: number;
  power: number;
  current: number;
  place: number | null;
  isWaiting: boolean;
  isLidOpen: boolean;
}

export function createChartData(): ChartData {
  return { timestamps: [], joins: [], kilnTemps: [], targets: [], caseTemps: [], powers: [], currents: [], places: [], waiting: [], lidOpen: [] };
}

function write(data: ChartData, i: number, point: ChartPoint) {
  data.timestamps[i] = point.time;
  data.kilnTemps[i] = point.kiln;
  data.targets[i] = point.target;
  data.caseTemps[i] = point.case;
  data.powers[i] = point.power;
  data.currents[i] = point.current;
  data.places[i] = point.place;
  data.waiting[i] = point.isWaiting;
  data.lidOpen[i] = point.isLidOpen;
}

/** Whether something happened here that must stay on the chart */
function isChange(data: ChartData, i: number): boolean {
  return i < 1 || data.joins.some(time => data.timestamps[i - 1] < time && time <= data.timestamps[i]) || data.waiting[i] !== data.waiting[i - 1] || data.lidOpen[i] !== data.lidOpen[i - 1]
    || (data.places[i] === null) !== (data.places[i - 1] === null) || (data.targets[i] === null) !== (data.targets[i - 1] === null)
    || (data.places[i] ?? 0) < (data.places[i - 1] ?? 0);
}

/** The latest point moves along until it's far enough from the one before */
export function addPoint(data: ChartData, point: ChartPoint) {
  const last = data.timestamps.length - 1;
  if (last >= 0 && point.time <= data.timestamps[last]) return;
  const isReplaced = last >= 1 && point.time - data.timestamps[last - 1] < SPACING && !isChange(data, last);
  write(data, isReplaced ? last : last + 1, point);
  if (data.timestamps.length > MAX_POINTS) {
    const { joins, ...lists } = data;
    Object.values(lists).forEach((list: unknown[]) => list.shift());
    if (joins.length && joins[0] < data.timestamps[0]) joins.shift();
  }
}

/** @param time When it was recorded, in Unix seconds */
export function fromHistory(point: DecodedHistoryPoint, time: number): ChartPoint {
  return {
    time, kiln: point.k, target: point.s > 0 ? point.s : null, case: point.c, power: point.p, current: point.amps,
    place: point.place, isWaiting: point.isWaiting, isLidOpen: point.isLidOpen,
  };
}

/** The states in which the history says how the run got to its place */
export function hasRun(state: FurnaceState): boolean {
  return state.mode === 2 && [2, 3, 4, 5, 6].includes(state.profile_state);
}

export function fromState(state: FurnaceState, time: number): ChartPoint {
  return {
    time, kiln: state.kiln_temp, target: state.set_temp > 0 ? state.set_temp : null, case: state.case_temp, power: state.heat_percent || 0,
    current: (state.element_current || 0) * (state.heat_percent || 0) / 100,
    place: hasRun(state) ? state.place_s : null, isWaiting: state.waiting_for_temperature, isLidOpen: state.lid_open,
  };
}
