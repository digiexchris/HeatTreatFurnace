// Utility functions

import type { LastRunInfo } from './types/state.js';

/** For example "1 h 5 min" */
export function formatDuration(seconds: number): string {
  if (seconds > 0 && seconds < 60) return `${Math.round(seconds)} s`;
  const minutes = Math.round(seconds / 60);
  const hours = Math.floor(minutes / 60);
  return [hours ? `${hours} h` : '', minutes % 60 || !hours ? `${minutes % 60} min` : ''].filter(Boolean).join(' ');
}

/** For example "3 h 40 min, 14.8 kWh". The energy is left out if it isn't known */
export function formatLastRun(run: LastRunInfo): string {
  return formatDuration(run.seconds) + (run.energyKwh === null ? '' : `, ${run.energyKwh.toFixed(1)} kWh`);
}

/** "today", "yesterday", or a date */
export function formatDay(ms: number, nowMs: number): string {
  const day = new Date(ms);
  const now = new Date(nowMs);
  const yesterday = new Date(now.getFullYear(), now.getMonth(), now.getDate() - 1);
  if (day.toDateString() === now.toDateString()) return 'today';
  if (day.toDateString() === yesterday.toDateString()) return 'yesterday';
  return day.toLocaleDateString([], { month: 'long', day: 'numeric', year: day.getFullYear() === now.getFullYear() ? undefined : 'numeric' });
}

/** When it was and whether the profile has changed since, such as "yesterday, before the last edit" */
export function describeLastRun(run: LastRunInfo, nowMs: number): string {
  return [run.endMs ? formatDay(run.endMs, nowMs) : '', run.isEdited ? 'before the last edit' : ''].filter(Boolean).join(', ');
}

/** A profile's name without its file extension */
export function toTitle(name: string): string {
  return name.replace(/\.json$/, '');
}

export function formatTemp(val: number | undefined): string {
  return val !== undefined ? `${val.toFixed(1)}°C` : '--';
}

export function formatTimeLabel(value: number): string {
  const date = new Date(value * 1000);
  return date.toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit' });
}

export function formatPreviewTimeLabel(baseMs: number, offsetMinutes: number): string {
  const ms = baseMs + Math.round(offsetMinutes * 60 * 1000);
  const date = new Date(ms);
  return date.toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit' });
}

export function getErrorMessage(err: unknown): string {
  if (err instanceof Error) return err.message;
  return String(err);
}

export function escapeHtml(str: string): string {
  return String(str).replace(/[&<>"']/g, c => 
    ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', '\'': '&#39;' }[c] as string)
  );
}

export function escapeAttr(value: string): string {
  return escapeHtml(value);
}

export function escapeJs(value: string): string {
  return String(value)
    .replace(/\\/g, '\\\\')
    .replace(/'/g, '\\\'')
    .replace(/"/g, '\\"')
    .replace(/\n/g, '\\n');
}

export function cssEscape(value: string): string {
  if (window.CSS && (window.CSS as { escape?: (s: string) => string }).escape) {
    return (window.CSS as { escape: (s: string) => string }).escape(value);
  }
  return String(value).replace(/[^a-zA-Z0-9_-]/g, match => `\\${match}`);
}

/** °C, for a profile that doesn't say. The firmware uses the same */
export const DEFAULT_START_TEMP = 20;

export interface Segment { target?: number; ramp_time?: Parameters<typeof timeToSeconds>[0]; dwell_time?: Parameters<typeof timeToSeconds>[0] }

/** The planned temperature line, in minutes from the start and °C */
export function buildCurve(segments: Segment[], startTemp: number): { minutes: number[]; temps: number[] } {
  const minutes = [0];
  const temps = [startTemp];
  let elapsed = 0;
  let temp = startTemp;
  const add = () => { minutes.push(elapsed / 60); temps.push(temp); };
  for (const segment of segments) {
    const target = segment.target ?? temp;
    const ramp = timeToSeconds(segment.ramp_time);
    const isMoving = ramp > 0 || target !== temp;
    elapsed += ramp;
    temp = target;
    if (isMoving) add();
    const dwell = timeToSeconds(segment.dwell_time);
    elapsed += dwell;
    if (dwell > 0) add();
  }
  return { minutes, temps };
}

export function timeToSeconds(field: { hours?: number; minutes?: number; seconds?: number } | null | undefined): number {
  if (!field) return 0;
  const hours = Number(field.hours) || 0;
  const minutes = Number(field.minutes) || 0;
  const seconds = Number(field.seconds) || 0;
  return hours * 3600 + minutes * 60 + seconds;
}

