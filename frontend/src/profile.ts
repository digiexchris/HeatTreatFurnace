// Profile files: reading, checking, and writing them.
//
// The firmware has the same checks with the same messages, in Storage/ProfileText.cpp. The files in testdata/profiles check both.

export type Unit = 'C' | 'F';

/** A temperature in °C, and times in seconds */
export interface Step {
  target: number;
  ramp: number;
  dwell: number;
}

/** Everything is in °C, whatever unit the file is in */
export interface Profile {
  description: string;
  unit: Unit;
  startTemp: number;
  /** Null to follow the preference, and 0 to never wait */
  waitWithin: number | null;
  steps: Step[];
}

/** In °C */
export interface Limits { min: number; max: number }

export const DEFAULT_START_TEMP = 20;
/** The lowest target the furnace accepts. The highest is a preference */
export const MIN_TARGET = 20;
export const MIN_WAIT = 3;
export const MAX_STEPS = 32;
export const MAX_TIME = 1000 * 3600;
const MAX_SIZE = 10240;

// To a thousandth, so that 2192°F is exactly 1200°C
const round = (value: number) => Math.round(value * 1000) / 1000;

export function toCelsius(temp: number, unit: Unit): number {
  return unit === 'F' ? round((temp - 32) / 1.8) : temp;
}

export function fromCelsius(temp: number, unit: Unit): number {
  return unit === 'F' ? temp * 1.8 + 32 : temp;
}

/** For a difference between temperatures, where 25°C is 45°F */
export function toCelsiusDegrees(degrees: number, unit: Unit): number {
  return unit === 'F' ? round(degrees / 1.8) : degrees;
}

export function fromCelsiusDegrees(degrees: number, unit: Unit): number {
  return unit === 'F' ? degrees * 1.8 : degrees;
}

/** Without zeros at the end */
export function formatNumber(value: number, decimals: number): string {
  return String(Number(value.toFixed(decimals)) + 0);
}

const formatWithUnit = (temp: number, unit: Unit) => `${formatNumber(fromCelsius(temp, unit), 1)}°${unit}`;
const formatLimits = ({ min, max }: Limits, unit: Unit) => `Your limits are ${formatNumber(fromCelsius(min, unit), 1)} to ${formatWithUnit(max, unit)}`;

function fail(message: string): never {
  throw new Error(message);
}

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function parseTime(value: unknown, problem: string): number {
  if (!isObject(value)) fail(problem);
  let total = 0;
  for (const [key, part] of Object.entries(value)) {
    const seconds = ({ hours: 3600, minutes: 60, seconds: 1 } as Record<string, number>)[key];
    if (!seconds || typeof part !== 'number' || !Number.isInteger(part) || part < 0 || part > 100000) fail(problem);
    total += seconds * part;
  }
  return total <= MAX_TIME ? total : fail(problem);
}

function parseStep(value: unknown, number: number): Step {
  const name = `Step ${number}`;
  if (!isObject(value)) fail(`${name} must be an object`);
  const step: Partial<Step> = {};
  for (const [key, item] of Object.entries(value)) {
    if (key === 'target') {
      step.target = typeof item === 'number' ? item : fail(`${name}: "target" must be a number`);
    } else if (key === 'ramp_time' || key === 'dwell_time') {
      step[key === 'ramp_time' ? 'ramp' : 'dwell'] =
        parseTime(item, `${name}: "${key}" must have whole hours, minutes, and seconds, up to 1000 hours`);
    } else {
      fail(`${name}: unknown setting "${key.slice(0, 32)}"`);
    }
  }
  return {
    target: step.target ?? fail(`${name} needs a "target"`),
    ramp: step.ramp ?? fail(`${name} needs a "ramp_time"`),
    dwell: step.dwell ?? fail(`${name} needs a "dwell_time"`),
  };
}

function parseSteps(value: unknown): Step[] {
  if (!Array.isArray(value)) fail('"segments" must be a list');
  return value.map((item, i) => {
    if (i >= MAX_STEPS) fail(`This profile has more than ${MAX_STEPS} steps`);
    return parseStep(item, i + 1);
  });
}

/** Read a profile file. Throws an error that says what's wrong. Doesn't check the temperature limits */
export function parseProfile(text: string): Profile {
  if (new TextEncoder().encode(text).length > MAX_SIZE) fail('This profile is larger than 10 KB');
  let file: unknown;
  try {
    file = JSON.parse(text);
  } catch {
    // Reported below
  }
  if (!isObject(file)) fail("This isn't valid JSON");

  const number = (value: unknown, key: string) => typeof value === 'number' ? value : fail(`"${key}" must be a number`);
  let description = '';
  let unit: Unit | undefined;
  let start: number | undefined;
  let wait: number | undefined;
  let steps: Step[] = [];
  for (const [key, value] of Object.entries(file)) {
    if (key === 'description') description = typeof value === 'string' ? value : fail('"description" must be text');
    else if (key === 'unit') unit = value === 'C' || value === 'F' ? value : fail('"unit" must be "C" or "F"');
    else if (key === 'start_temp') start = number(value, key);
    else if (key === 'wait_within') wait = number(value, key);
    else if (key === 'segments') steps = parseSteps(value);
    else fail(`Unknown setting "${key.slice(0, 32)}"`);
  }

  if (!unit) return fail('This profile doesn\'t say which unit it\'s in. Add "unit": "C" or "unit": "F" to it');
  if (!steps.length) fail('This profile has no steps. Add one in the editor');
  const fileUnit = unit;
  const waitWithin = wait === undefined ? null : toCelsiusDegrees(wait, unit);
  if (waitWithin !== null && waitWithin !== 0 && waitWithin < MIN_WAIT) {
    fail(`"wait_within" must be 0, or at least ${formatNumber(fromCelsiusDegrees(MIN_WAIT, unit), 1)}°${unit}`);
  }
  return {
    description,
    unit,
    startTemp: start === undefined ? DEFAULT_START_TEMP : toCelsius(start, unit),
    waitWithin,
    steps: steps.map(step => ({ ...step, target: toCelsius(step.target, fileUnit) })),
  };
}

/** Throws an error if the furnace can't run it */
export function checkLimits(profile: Profile, limits: Limits) {
  const isOutside = (temp: number) => !(temp >= limits.min && temp <= limits.max);
  const { unit } = profile;
  if (isOutside(profile.startTemp)) fail(`The start temperature is ${formatWithUnit(profile.startTemp, unit)}. ${formatLimits(limits, unit)}`);
  profile.steps.forEach((step, i) => {
    if (isOutside(step.target)) fail(`Step ${i + 1} has a target of ${formatWithUnit(step.target, unit)}. ${formatLimits(limits, unit)}`);
  });
}

export function splitTime(time: number): { hours: number; minutes: number; seconds: number } {
  return { hours: Math.floor(time / 3600), minutes: Math.floor(time / 60) % 60, seconds: time % 60 };
}

/** The file for a profile, in its own unit */
export function writeProfile(profile: Profile): string {
  const { unit } = profile;
  const temp = (value: number) => Number(formatNumber(fromCelsius(value, unit), 2));
  return `${JSON.stringify({
    description: profile.description,
    unit,
    start_temp: temp(profile.startTemp),
    ...(profile.waitWithin === null ? {} : { wait_within: Number(formatNumber(fromCelsiusDegrees(profile.waitWithin, unit), 2)) }),
    segments: profile.steps.map(step => ({
      target: temp(step.target),
      ramp_time: splitTime(step.ramp),
      dwell_time: splitTime(step.dwell),
    })),
  }, null, 2)}\n`;
}

/** The planned temperature line, in minutes from the start and °C */
export function buildCurve(profile: Pick<Profile, 'startTemp' | 'steps'>): { minutes: number[]; temps: number[] } {
  const minutes = [0];
  const temps = [profile.startTemp];
  let elapsed = 0;
  let temp = profile.startTemp;
  const add = () => { minutes.push(elapsed / 60); temps.push(temp); };
  for (const { target, ramp, dwell } of profile.steps) {
    const isMoving = ramp > 0 || target !== temp;
    elapsed += ramp;
    temp = target;
    if (isMoving) add();
    elapsed += dwell;
    if (dwell > 0) add();
  }
  return { minutes, temps };
}
