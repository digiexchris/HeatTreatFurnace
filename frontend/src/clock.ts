// Turns the furnace's clock into dates

import { furnaceNow, setFurnaceNow } from './state.js';

/**
 * The furnace has no battery, so a restart loses the time of day. Everything it records has clock seconds, which always
 * go up, even across restarts. For each startup, it says what time it was when its clock was at 0, if it ever knew
 */
export interface Startup {
  start: number; // Clock seconds
  zeroMs: number; // Since 1970, or 0 if unknown
}

/** Unix ms on this computer or phone when the furnace's clock was at 0. Null until the furnace says what its clock shows */
let anchor: number | null = null;
/** Added to a date from the furnace to agree with this computer or phone */
let correction = 0;
let onReady: (() => void)[] = [];

/** On each new connection, as the furnace may have restarted */
export function forgetClock() {
  anchor = null;
  onReady = [];
}

/** @param dateMs What the furnace thinks the time is, or 0 if it doesn't know */
export function setClock(clockMs: number, dateMs: number) {
  anchor ??= Date.now() - clockMs;
  const now = anchor + clockMs;
  correction = dateMs ? now - dateMs : 0;
  setFurnaceNow(now);
  onReady.forEach(resolve => resolve());
  onReady = [];
}

/** What the furnace's clock shows now, in seconds */
export function getClockSeconds(): number {
  return ((furnaceNow ?? 0) - (anchor ?? 0)) / 1000;
}

export function waitForClock(): Promise<void> {
  return anchor === null ? new Promise(resolve => onReady.push(resolve)) : Promise.resolve();
}

/** A date from the furnace, or 0 if unknown */
export function toLocal(dateMs: number): number {
  return dateMs ? dateMs + correction : 0;
}

/** This computer or phone knows what time it is now, even if the furnace doesn't */
export function dateCurrent(startups: Startup[]): Startup[] {
  return startups.map((startup, i) => i === startups.length - 1 && anchor !== null ? { ...startup, zeroMs: anchor - correction } : startup);
}

export interface Dates {
  /** Unix seconds, oldest first */
  times: number[];
  /** The first item after a restart, when how long the furnace was off isn't known */
  joins: number[];
  /** If not, the first is at 0 */
  areKnown: boolean;
}

/** How far apart to show the two sides of a restart, if the real time isn't known */
const JOIN = 300;

/**
 * Work out when things were recorded
 * @param seconds Clock seconds, oldest first
 * @param saved Unix ms from the furnace, if the item has its own, or 0
 */
export function findDates(seconds: number[], startups: Startup[], saved: number[] = []): Dates {
  const times: number[] = new Array(seconds.length);
  const joins: number[] = [];
  let areKnown = false;
  let next = seconds.length; // The start of the part after this one

  while (next > 0) {
    const end = next - 1;
    let i = startups.length - 1;
    while (i >= 0 && startups[i].start > seconds[end]) i--;
    const from = i >= 0 ? startups[i].start : 0;
    let first = end;
    while (first > 0 && seconds[first - 1] >= from) first--;

    let zero = i >= 0 ? toLocal(startups[i].zeroMs) : 0;
    if (!zero) {
      const dated = saved.findIndex((date, at) => at >= first && at <= end && date > 0);
      if (dated >= 0) zero = toLocal(saved[dated]) - seconds[dated] * 1000;
    }

    const isDated = zero !== 0;
    let offset = zero / 1000;
    const isLast = next === seconds.length;
    // Clocks can disagree, but the order is always known
    if (!isLast && (!isDated || !areKnown || seconds[end] + offset >= times[next])) {
      if (isDated && !areKnown) {
        // Everything after it was only placed for now
        const shift = seconds[end] + offset + JOIN - times[next];
        for (let at = next; at < times.length; at++) times[at] += shift;
      } else {
        offset = times[next] - JOIN - seconds[end];
      }
      joins.push(next);
    }
    areKnown ||= isDated;
    for (let at = first; at <= end; at++) times[at] = seconds[at] + offset;
    next = first;
  }

  if (!areKnown && times.length) {
    const start = times[0];
    for (let at = 0; at < times.length; at++) times[at] -= start;
  }
  return { times, joins: joins.reverse(), areKnown };
}
