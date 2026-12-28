// The unit that this browser shows temperatures in. Everything else on the page, and the furnace, works in °C

import { formatNumber, fromCelsius, fromCelsiusDegrees, toCelsius } from './profile.js';
import type { Unit } from './profile.js';

const KEY = 'temperatureUnit';

function getSaved(): Unit {
  try {
    return window.localStorage.getItem(KEY) === 'F' ? 'F' : 'C';
  } catch {
    return 'C';
  }
}

let unit = getSaved();
const listeners: ((before: Unit) => void)[] = [];

export function getUnit(): Unit {
  return unit;
}

export function onUnitChange(listener: (before: Unit) => void) {
  listeners.push(listener);
}

export function setUnit(newUnit: Unit) {
  if (newUnit === unit) return;
  const before = unit;
  unit = newUnit;
  window.localStorage.setItem(KEY, unit);
  listeners.forEach(listener => listener(before));
}

export function formatTemp(temp: number | undefined, decimals = 1): string {
  return temp !== undefined ? `${fromCelsius(temp, unit).toFixed(decimals)}°${unit}` : '--';
}

/** A difference between temperatures, to a whole degree */
export function formatDegrees(difference: number): string {
  return `${Math.round(fromCelsiusDegrees(difference, unit))}°${unit}`;
}

/** Text typed in one unit, as it would be typed in the one shown now */
export function convertText(text: string, before: Unit): string {
  const temp = parseFloat(text);
  return Number.isNaN(temp) ? text : formatNumber(fromCelsius(toCelsius(temp, before), unit), 1);
}

/** The furnace's own messages are always in °C */
export function convertMessage(message: string): string {
  if (!message.startsWith('Enter a temperature')) return message;
  return message.replace(/(-?\d+)°C/g, (_, temp) => `${formatNumber(fromCelsius(Number(temp), unit), 0)}°${unit}`);
}

/** Where to put gridlines, in °C, so that they're at round numbers in the unit shown */
export function getTempTicks(lowest: number, highest: number, step: number): number[] {
  let shown = step;
  if (unit === 'F') {
    const scale = 10 ** Math.floor(Math.log10(step * 1.8));
    shown = [1, 2, 5, 10].map(n => n * scale).find(n => n >= step * 1.5) ?? step * 2;
  }
  const ticks: number[] = [];
  const last = fromCelsius(highest, unit) + shown / 1000;
  for (let tick = Math.ceil(fromCelsius(lowest, unit) / shown - 0.001) * shown; tick <= last; tick += shown) ticks.push(toCelsius(tick, unit));
  return ticks;
}

export function formatTick(temp: number): string {
  return formatNumber(fromCelsius(temp, unit), 1);
}
