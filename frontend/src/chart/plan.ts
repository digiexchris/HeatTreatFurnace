// Where the loaded profile's line goes on a chart that runs in real time

import type { ChartData, ProfileCurve } from '../types/state.js';
import { formatDuration } from '../utils.js';
import { say } from '../equipment.js';
import { formatDegrees, formatTemp } from '../units.js';

export interface Point { time: number; temp: number }

/** What the furnace says about the loaded profile. Places are seconds from its start */
export interface Place {
  place: number;
  /** Whether a run is in progress, stopped, paused, or completed, so the history says how it got here */
  hasRun: boolean;
}

export function getLength(curve: ProfileCurve): number {
  return curve.durationMinutes * 60;
}

/** The planned temperature. In a sudden change, the temperature after it */
export function getTempAt(curve: ProfileCurve, place: number): number {
  const minutes = place / 60;
  const { times, temps } = curve;
  let i = times.length - 1;
  while (i > 0 && times[i] > minutes) i--;
  if (i === times.length - 1) return temps[i];
  return temps[i] + (temps[i + 1] - temps[i]) * (minutes - times[i]) / (times[i + 1] - times[i]);
}

export interface Pass { place: number; isHeating: boolean }

/** Every time the profile passes through a temperature */
export function findPasses(curve: ProfileCurve, temp: number): Pass[] {
  const found: Pass[] = [];
  const last = getLength(curve) - 1;
  for (let i = 1; i < curve.times.length; i++) {
    const [from, to] = [curve.temps[i - 1], curve.temps[i]];
    if (from === to || (temp - from) * (temp - to) > 0) continue;
    const [start, end] = [curve.times[i - 1] * 60, curve.times[i] * 60];
    const place = Math.min(last, Math.round(start + (end - start) * (temp - from) / (to - from)));
    if (!found.some(pass => Math.abs(pass.place - place) < 1)) found.push({ place, isHeating: to > from });
  }
  return found;
}

export interface Step { index: number; count: number; isDwell: boolean; target: number; from: number; left: number }

export function findStep(curve: ProfileCurve | null, place: number): Step | null {
  const segments = curve?.segments ?? [];
  let start = 0;
  let from = curve?.temps[0] ?? 0;
  for (const [index, segment] of segments.entries()) {
    const rampEnd = start + segment.ramp;
    const end = rampEnd + segment.dwell;
    if (place < end || index === segments.length - 1) {
      const isDwell = place >= rampEnd;
      return { index, count: segments.length, isDwell, target: segment.target, from, left: Math.max(0, (isDwell ? end : rampEnd) - place) };
    }
    start = end;
    from = segment.target;
  }
  return null;
}

export function describeStep(step: Step): string {
  const temp = formatTemp(step.target);
  if (step.isDwell) return `holding ${temp}`;
  return `${step.target < step.from ? 'cooling' : 'heating'} to ${temp}`;
}

/** For example "45 min in: step 2, heating to 200.0°C" */
export function describePlace(curve: ProfileCurve, place: number): string {
  const step = findStep(curve, place);
  return `${place > 0 ? `${formatDuration(place)} in` : 'the beginning'}${step ? `: step ${step.index + 1}, ${describeStep(step)}` : ''}`;
}

/** Further from the target than this, the furnace catches up first */
const CLOSE = 25;

/** heatBy is in °C, and 0 if it's already close */
export interface Consequences { heatBy: number; notes: string[] }

/** What going to a place means, compared with carrying on from another */
export function describeJump(curve: ProfileCurve, place: number, from: number, kilnTemp: number): Consequences {
  const difference = getTempAt(curve, place) - kilnTemp;
  const notes: string[] = [];
  if (difference < -CLOSE) {
    notes.push(say(`The furnace cools down by ${formatDegrees(-difference)} first, with the heat off.${difference < -100 ? ' This can take hours.' : ''}`));
  }
  if (place < from) notes.push(`Repeats ${formatDuration(from - place)}.`);
  let end = 0;
  for (const segment of curve.segments) {
    end += segment.ramp;
    const skipped = Math.min(place, end + segment.dwell) - Math.max(from, end);
    if (skipped > 0) notes.push(`Skips ${formatDuration(skipped)} of the dwell at ${formatTemp(segment.target)}.`);
    end += segment.dwell;
  }
  notes.push(`${formatDuration(getLength(curve) - place)} of the profile left.`);
  return { heatBy: difference > CLOSE ? difference : 0, notes };
}

/** The history is recorded every 30 seconds, so a smaller jump can't be told from normal progress */
const SLACK = 35;

/**
 * Links places in the profile to times. It's stretched where the run waited, was paused, or was stopped,
 * so what's left always begins now. The part before a run began, or before a jump, leads up to it
 */
export class Timeline {
  /** Recorded places since the run began or last jumped, oldest first */
  private readonly passed: { time: number; place: number }[] = [];

  constructor(private readonly curve: ProfileCurve, data: ChartData, { place, hasRun }: Place, now: number) {
    let next = { time: now, place };
    this.passed.push(next);
    for (let i = data.timestamps.length - 1; hasRun && i >= 0; i--) {
      const time = data.timestamps[i];
      const recorded = data.places[i];
      if (time >= now) continue;
      if (recorded === null || recorded > next.place || next.place - recorded > next.time - time + SLACK) break;
      next = { time, place: recorded };
      this.passed.push(next);
    }
    this.passed.reverse();
  }

  get start() { return this.getTime(0); }
  get end() { return this.getTime(getLength(this.curve)); }

  getTime(place: number): number {
    const first = this.passed[0];
    const last = this.passed[this.passed.length - 1];
    if (place <= first.place) return first.time - (first.place - place);
    if (place >= last.place) return last.time + (place - last.place);
    const i = this.passed.findIndex(point => point.place >= place);
    const [a, b] = [this.passed[i - 1], this.passed[i]];
    return a.time + (b.time - a.time) * (place - a.place) / (b.place - a.place);
  }

  /** The place at a time, or null before the beginning or from the end on */
  getPlace(time: number): number | null {
    const first = this.passed[0];
    const last = this.passed[this.passed.length - 1];
    let place = 0;
    if (time <= first.time) place = first.place - (first.time - time);
    else if (time >= last.time) place = last.place + (time - last.time);
    else {
      const i = this.passed.findIndex(point => point.time >= time);
      const [a, b] = [this.passed[i - 1], this.passed[i]];
      place = a.place + (b.place - a.place) * (time - a.time) / (b.time - a.time);
    }
    return place < 0 || place >= getLength(this.curve) ? null : place;
  }

  /** Corners of the profile, which are drawn exactly and easy to pick */
  getCorners(): { place: number; time: number }[] {
    return this.curve.times.map(minutes => ({ place: minutes * 60, time: this.getTime(minutes * 60) }));
  }

  getLine(): Point[] {
    const length = getLength(this.curve);
    const points = [
      ...this.passed.filter(({ place }) => place < length).map(({ time, place }) => ({ time, temp: getTempAt(this.curve, place) })),
      ...this.curve.times.map((minutes, i) => ({ time: this.getTime(minutes * 60), temp: this.curve.temps[i] })),
    ];
    // Stable, so both ends of a sudden change stay in order. A chart can't have two points at once
    points.sort((a, b) => a.time - b.time);
    for (let i = 1; i < points.length; i++) {
      if (points[i].time <= points[i - 1].time) points[i].time = points[i - 1].time + 0.001;
    }
    return points;
  }
}
