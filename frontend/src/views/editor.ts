// Profile editor: a form and a graph of the same profile

import { say } from '../equipment.js';
import { getUnit } from '../units.js';
import { ws, preferences, previewCache, state } from '../state.js';
import { escapeHtml, formatDuration, getErrorMessage, toTitle } from '../utils.js';
import {
  buildCurve, checkLimits, DEFAULT_START_TEMP, formatNumber, fromCelsius, fromCelsiusDegrees, MAX_STEPS, MAX_TIME, MIN_TARGET, MIN_WAIT,
  parseProfile, splitTime, toCelsius, toCelsiusDegrees, writeProfile,
} from '../profile.js';
import type { Limits, Profile, Step, Unit } from '../profile.js';
import { fetchPreferences } from './preferences.js';
import { loadProfileSelect } from './profiles.js';
import {
  encodeGetProfileRequest, encodeListProfilesRequest, encodeSaveProfileRequest, sendRequest,
  DecodedProfileContentResponse, DecodedProfileListResponse,
} from '../flatbuffers.js';

const NOT_CONNECTED = () => say('Not connected to the furnace.');
/** The same as the firmware's */
const NAME_PATTERN = /^[A-Za-z0-9 _-][A-Za-z0-9 ._-]{0,58}$/;
const TIME_PARTS = [['hours', 3600], ['minutes', 60], ['seconds', 1]] as const;
/** Points on the graph can't be closer together than this, in seconds */
const MIN_GAP = 60;

let draft: Profile | null = null;
/** The file being edited, or null for a new one */
let filename: string | null = null;
let savedText = '';
let names: string[] = [];
/** The name the user has agreed to replace */
let replaceName: string | null = null;
let hasSeconds = false;

const get = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;
const input = (id: string) => get<HTMLInputElement>(id);

function getLimits(): Limits {
  return { min: MIN_TARGET, max: Number(preferences.MAX_Temperature ?? 1200) };
}

function getName(): string {
  return toTitle(input('editorName').value.trim());
}

const degrees = () => `°${draft?.unit ?? 'C'}`;
const showTemp = (temp: number) => formatNumber(fromCelsius(temp, draft?.unit ?? 'C'), 2);
const showDegrees = (difference: number, decimals = 2) => formatNumber(fromCelsiusDegrees(difference, draft?.unit ?? 'C'), decimals);
/** For sentences, where a tenth of a degree is plenty */
const describeTemp = (temp: number) => `${formatNumber(fromCelsius(temp, draft?.unit ?? 'C'), 1)}${degrees()}`;

/** Not a number if it's empty */
function readNumber(id: string): number {
  const text = input(id).value.trim().replace(',', '.');
  return text === '' ? NaN : Number(text);
}

function readTemp(id: string): number {
  return toCelsius(readNumber(id), draft?.unit ?? 'C');
}

function isTempValid(temp: number): boolean {
  const { min, max } = getLimits();
  return temp >= min && temp <= max;
}

function getTempProblem(): string {
  const { min, max } = getLimits();
  return `Enter a temperature from ${formatNumber(fromCelsius(min, draft?.unit ?? 'C'), 1)} to ${describeTemp(max)}.`;
}

/** Everything that would be saved, to tell whether anything has changed */
function getSnapshot(): string {
  return draft ? `${getName()}\n${writeProfile(draft)}` : '';
}

function getSocket(): WebSocket {
  if (!ws || ws.readyState !== WebSocket.OPEN) throw new Error(NOT_CONNECTED());
  return ws;
}

export function showProfilesError(title: string, message = '') {
  get('profilesError').innerHTML = title && `<div class="notice bad"><b>${escapeHtml(title)}</b><span>${escapeHtml(message)}</span></div>`;
}

/** Shows an uploaded file's problem, with a link to the format */
function showUploadError(name: string, message: string) {
  showProfilesError(`${name} wasn't uploaded`, message);
  get('profilesError').firstElementChild?.insertAdjacentHTML('beforeend',
    '<a href="https://github.com/digiexchris/HeatTreatFurnace/wiki/Profile-file-format" target="_blank" rel="noopener">Profile file format</a>');
}

function isDiscardAgreed(): boolean {
  return !draft || getSnapshot() === savedText || window.confirm('Discard your changes to this profile?');
}

function show(profile: Profile, name: string, title: string, isSaved: boolean) {
  draft = profile;
  replaceName = null;
  hasSeconds = profile.steps.some(step => step.ramp % 60 || step.dwell % 60);
  get('editorTitle').textContent = title;
  input('editorName').value = name;
  input('editorDescription').value = profile.description;
  input('editorDefaultWait').checked = profile.waitWithin === null;
  get('editorError').textContent = '';
  showUnit();
  savedText = isSaved ? getSnapshot() : '';
  window.location.hash = '#/editor';
  get('editorTitle').scrollIntoView();
}

/** The limits, default wait, and names already used. The editor works without them */
async function loadSurroundings(socket: WebSocket) {
  await fetchPreferences(socket);
  const { profiles } = await sendRequest(socket, encodeListProfilesRequest()) as DecodedProfileListResponse;
  names = profiles.map(profile => toTitle(profile.name));
}

export async function createProfile() {
  if (!isDiscardAgreed()) return;
  showProfilesError('');
  try {
    await loadSurroundings(getSocket());
  } catch {
    // The defaults will do until it's saved
  }
  filename = null;
  show({ description: '', unit: getUnit(), startTemp: DEFAULT_START_TEMP, waitWithin: null, steps: [{ target: getUnit() === 'F' ? toCelsius(1000, 'F') : 500, ramp: 3600, dwell: 1800 }] }, '', 'New profile', false);
  savedText = getSnapshot();
  input('editorName').focus();
}

export async function editProfile(name: string) {
  if (!isDiscardAgreed()) return;
  showProfilesError('');
  try {
    const socket = getSocket();
    await loadSurroundings(socket);
    const { content } = await sendRequest(socket, encodeGetProfileRequest(name)) as DecodedProfileContentResponse;
    const profile = parseProfile(content);
    filename = name;
    show(profile, toTitle(name), `Edit ${toTitle(name)}`, true);
  } catch (err) {
    showProfilesError(`${toTitle(name)} can't be opened`, getErrorMessage(err));
  }
}

/** Start a new profile if the page was opened without choosing one */
export function openEditor() {
  if (draft) drawGraph();
  else void createProfile();
}

export async function uploadProfile(file: File) {
  showProfilesError('');
  try {
    // Large enough to be a mistake, such as a video
    const text = file.size > 1e6 ? ' '.repeat(20000) : await file.text();
    try {
      await loadSurroundings(getSocket());
    } catch {
      // Checked again when it's saved
    }
    const profile = parseProfile(text);
    checkLimits(profile, getLimits());
    if (!isDiscardAgreed()) return;
    filename = null;
    show(profile, toTitle(file.name), 'Check the uploaded profile', false);
  } catch (err) {
    showUploadError(file.name, getErrorMessage(err));
  }
}

export async function downloadProfile(name: string) {
  showProfilesError('');
  try {
    const { content } = await sendRequest(getSocket(), encodeGetProfileRequest(name)) as DecodedProfileContentResponse;
    const url = URL.createObjectURL(new Blob([content], { type: 'application/json' }));
    const link = document.createElement('a');
    link.href = url;
    link.download = name;
    link.click();
    URL.revokeObjectURL(url);
  } catch (err) {
    showProfilesError(`${toTitle(name)} wasn't downloaded`, getErrorMessage(err));
  }
}

export async function saveProfile() {
  if (!draft || !check()) return;
  const name = getName();
  const isReplacing = names.includes(name) && (filename === null || toTitle(filename) !== name);
  if (isReplacing && replaceName !== name) {
    replaceName = name;
    check();
    return;
  }
  const text = writeProfile(draft);
  try {
    checkLimits(parseProfile(text), getLimits());
    await sendRequest(getSocket(), encodeSaveProfileRequest(`${name}.json`, text));
    previewCache.delete(`${name}.json`);
    draft = null;
    void loadProfileSelect();
    window.location.hash = '#/profiles';
  } catch (err) {
    get('editorError').textContent = `The profile wasn't saved. ${getErrorMessage(err)}`;
  }
}

export function cancelEdit() {
  if (!isDiscardAgreed()) return;
  draft = null;
  window.location.hash = '#/profiles';
}

export function setEditorUnit(unit: Unit) {
  if (!draft || draft.unit === unit) return;
  draft.unit = unit;
  showUnit();
}

/** Fill in every number, in the profile's unit */
function showUnit() {
  if (!draft) return;
  for (const unit of ['C', 'F']) get(`editorUnit${unit}`).setAttribute('aria-pressed', String(draft.unit === unit));
  document.querySelectorAll('#view-editor .unit-name').forEach(el => { el.textContent = degrees(); });
  input('editorStart').value = showTemp(draft.startTemp);
  const defaultWait = Number(preferences.Profile_Wait ?? 25);
  get('editorDefaultWaitText').textContent = defaultWait === 0
    ? 'Use the default from Preferences (now never waits)' : `Use the default from Preferences (now ${showDegrees(defaultWait, 1)}${degrees()})`;
  input('editorWait').value = showDegrees(draft.waitWithin ?? (defaultWait || 25), draft.waitWithin === null ? 0 : 2);
  showSteps();
}

function showSteps() {
  if (!draft) return;
  const { steps } = draft;
  const icon = (name: string) => `<svg class="icon" aria-hidden="true"><use href="#icon-${name}"/></svg>`;
  const parts = TIME_PARTS.filter(([name]) => hasSeconds || name !== 'seconds');
  const time = (i: number, kind: 'ramp' | 'dwell', name: string) => `<fieldset><legend>${name}</legend>${parts.map(([part]) =>
    `<label>${part}<input id="step${i}_${kind}_${part}" value="${splitTime(steps[i][kind])[part]}" inputmode="numeric" aria-describedby="step${i}_note"></label>`).join('')}</fieldset>`;
  get('editorSteps').innerHTML = steps.map((step, i) => `
    <div class="card step">
      <div class="step-head"><h2>Step ${i + 1}</h2><div class="step-actions">
        <button type="button" class="btn-small" data-move="${i},-1" aria-label="Move step ${i + 1} up" ${i ? '' : 'disabled'}>${icon('up')}</button>
        <button type="button" class="btn-small" data-move="${i},1" aria-label="Move step ${i + 1} down" ${i < steps.length - 1 ? '' : 'disabled'}>${icon('down')}</button>
        <button type="button" class="btn-small" data-remove="${i}" aria-label="Remove step ${i + 1}" ${steps.length > 1 ? '' : 'disabled'}>Remove</button>
      </div></div>
      <label class="step-target">Target, ${degrees()}<input id="step${i}_target" value="${showTemp(step.target)}" inputmode="decimal" aria-describedby="step${i}_note"></label>
      ${time(i, 'ramp', 'Ramp time')}${time(i, 'dwell', 'Dwell time')}
      <p class="field-note" id="step${i}_note"></p>
    </div>`).join('');
  input('editorAdd').disabled = steps.length >= MAX_STEPS;
  check();
}

function setNote(id: string, inputs: string[], problem: string, text: string) {
  const note = get(id);
  note.classList.toggle('problem', problem !== '');
  note.textContent = problem || text;
  for (const name of inputs) input(name).setAttribute('aria-invalid', String(problem !== ''));
}

/** Reads one of the step's times. Not a number if any part of it isn't valid */
function readTime(i: number, kind: 'ramp' | 'dwell'): number {
  let total = 0;
  for (const [part, seconds] of TIME_PARTS) {
    const id = `step${i}_${kind}_${part}`;
    if (!document.getElementById(id)) continue;
    const value = readNumber(id);
    const isValid = Number.isInteger(value) && value >= 0 && value <= 100000;
    input(id).setAttribute('aria-invalid', String(!isValid));
    total += isValid ? value * seconds : NaN;
  }
  return total <= MAX_TIME ? total : NaN;
}

function describeRamp(step: Step, from: number): string {
  if (step.target === from) return `Stays at ${describeTemp(from)}`;
  if (!step.ramp) return `No ramp: goes to ${describeTemp(step.target)} as fast as it can`;
  const rate = showDegrees(Math.abs(step.target - from) / (step.ramp / 60), 1);
  return `${step.target > from ? 'Heats' : 'Cools'} from ${describeTemp(from)} at ${rate}${degrees()} per minute`;
}

/** Read the form into the profile, and explain any mistakes. Returns true if it can be saved */
function check(): boolean {
  if (!draft) return false;
  let isValid = true;
  const report = (id: string, inputs: string[], problem: string, text = '') => {
    if (problem) isValid = false;
    setNote(id, inputs, problem, text);
  };

  const name = getName();
  const isNameValid = NAME_PATTERN.test(name);
  const isCopy = filename !== null && name !== toTitle(filename);
  // An empty name isn't a mistake until they've had the chance to type one
  if (!isNameValid) isValid = false;
  setNote('editorNameNote', ['editorName'], name && !isNameValid ? 'Use up to 59 letters, digits, spaces, and . _ -' : '',
    !name ? 'Enter a name.' : isCopy ? `Saves a new profile. ${toTitle(filename ?? '')} stays as it is.` : '');
  draft.description = input('editorDescription').value;

  const start = readTemp('editorStart');
  if (isTempValid(start)) draft.startTemp = start;
  report('editorStartNote', ['editorStart'], isTempValid(start) ? '' : getTempProblem(), say('The furnace goes here first, as fast as it can. Then step 1 begins.'));

  draft.steps.forEach((step, i) => {
    const target = readTemp(`step${i}_target`);
    const ramp = readTime(i, 'ramp');
    const dwell = readTime(i, 'dwell');
    const isTargetValid = isTempValid(target);
    if (isTargetValid) step.target = target;
    if (!Number.isNaN(ramp)) step.ramp = ramp;
    if (!Number.isNaN(dwell)) step.dwell = dwell;
    const isTimeValid = !Number.isNaN(ramp + dwell);
    const from = i ? draft!.steps[i - 1].target : draft!.startTemp;
    report(`step${i}_note`, [], !isTargetValid ? getTempProblem() : isTimeValid ? '' : 'Enter times in whole numbers, up to 1000 hours.', describeRamp(step, from));
    input(`step${i}_target`).setAttribute('aria-invalid', String(!isTargetValid));
  });

  const isDefault = input('editorDefaultWait').checked;
  const wait = toCelsiusDegrees(readNumber('editorWait'), draft.unit);
  const isWaitValid = isDefault || wait === 0 || wait >= MIN_WAIT;
  get('editorWaitBox').hidden = isDefault;
  if (isWaitValid) draft.waitWithin = isDefault ? null : wait;
  report('editorWaitNote', ['editorWait'], isWaitValid ? '' : `Enter ${showDegrees(MIN_WAIT, 1)} or more, or 0 to never wait.`,
    wait === 0 ? say("Never waits. Dwell time counts down even if the furnace hasn't reached the target.")
      : say('The profile pauses until the furnace is this close to its target.'));

  if (replaceName !== name) replaceName = null;
  const save = input('editorSave');
  save.disabled = !isValid;
  save.textContent = replaceName ? `Replace the existing "${replaceName}"` : 'Save Profile';
  get('editorSaveNote').textContent = state.profile_name === filename && state.mode === 2 && filename && !isCopy
    ? say('This profile is loaded now. The furnace keeps using the old version until you load it again.') : `Saved in ${degrees()}.`;
  drawGraph();
  return isValid;
}

// The graph

/** A point that can be dragged: the end of a step's ramp, or of its dwell */
interface Handle { step: number; isDwell: boolean }
interface Scale { maxTime: number; maxTemp: number; grid: number; toTime: (px: number) => number; toTemp: (px: number) => number }

let scale: Scale | null = null;
let drag: { handle: Handle; steps: Step[]; x: number; y: number; isTimeMoved: boolean; isTempMoved: boolean } | null = null;
let active = '';

const toId = ({ step, isDwell }: Handle) => `${step},${isDwell ? 1 : 0}`;
const fromId = (id: string): Handle => ({ step: Number(id.split(',')[0]), isDwell: id.endsWith(',1') });
const getStartTime = (steps: Step[], index: number) => steps.slice(0, index).reduce((total, step) => total + step.ramp + step.dwell, 0);
const clamp = (value: number, min: number, max: number) => Math.min(max, Math.max(min, value));

function getTime(steps: Step[], { step, isDwell }: Handle): number {
  return getStartTime(steps, step) + steps[step].ramp + (isDwell ? steps[step].dwell : 0);
}

/** Moves one point. It stops at its neighbours, which stay where they are */
function movePoint(original: Step[], handle: Handle, time: number, target: number): Step[] {
  const steps = original.map(step => ({ ...step }));
  const step = steps[handle.step];
  const next = steps[handle.step + 1];
  const start = getStartTime(steps, handle.step);
  const { min, max } = getLimits();
  const hasDwell = original[handle.step].dwell > 0;
  if (!handle.isDwell && hasDwell) {
    const end = start + step.ramp + step.dwell;
    const at = clamp(time, start, Math.max(start, end - MIN_GAP));
    step.ramp = at - start;
    step.dwell = end - at;
  } else {
    const nextEnd = next ? start + step.ramp + step.dwell + next.ramp : Infinity;
    const first = hasDwell ? start + step.ramp + MIN_GAP : start;
    const longest = (hasDwell ? start + step.ramp : start) + MAX_TIME;
    const at = clamp(time, Math.min(first, nextEnd), Math.min(nextEnd, longest));
    if (hasDwell) step.dwell = at - start - step.ramp;
    else step.ramp = at - start;
    if (next) next.ramp = Math.min(MAX_TIME, nextEnd - at);
  }
  step.target = clamp(target, min, max);
  return steps;
}

export function drawGraph() {
  const svg = document.getElementById('editorGraph') as unknown as SVGSVGElement | null;
  if (!draft || !svg || !svg.clientWidth) return;
  const { clientWidth: width, clientHeight: height } = svg;
  const { steps, unit } = draft;
  const { minutes, temps } = buildCurve(draft);
  const [left, right, top, bottom] = [46, 18, 26, 26];
  if (!drag || !scale) {
    const highest = fromCelsius(Math.max(...temps), unit);
    const grid = [50, 100, 200, 300, 500].find(size => size * 4 >= highest) ?? 1000;
    const maxTime = Math.max(600, minutes[minutes.length - 1] * 60) * 1.08;
    const maxTemp = Math.ceil((highest + 1) / grid) * grid;
    scale = {
      maxTime, maxTemp, grid,
      toTime: px => (px / (width - left - right)) * maxTime,
      toTemp: px => (-px / (height - top - bottom)) * maxTemp,
    };
  }
  const { maxTime, maxTemp, grid } = scale;
  const x = (time: number) => left + (width - left - right) * time / maxTime;
  const y = (temp: number) => top + (height - top - bottom) * (1 - fromCelsius(temp, unit) / maxTemp);

  let html = '';
  for (let temp = 0; temp <= maxTemp; temp += grid) {
    const at = y(toCelsius(temp, unit));
    html += `<path class="grid" d="M${left} ${at}H${width - right}"/><text x="${left - 6}" y="${at + 4}" text-anchor="end">${temp}°</text>`;
  }
  const interval = [15, 30, 60, 120, 240, 480, 1440, 2880, 7200].map(value => value * 60).find(value => maxTime / value <= (width < 400 ? 4 : 6)) ?? 864000;
  for (let time = 0; time <= maxTime; time += interval) {
    html += `<text x="${x(time)}" y="${height - 6}" text-anchor="${!time ? 'start' : x(time) > width - right - 34 ? 'end' : 'middle'}">${time ? formatDuration(time) : 'Start'}</text>`;
  }
  html += `<path class="line" d="M${temps.map((temp, i) => `${x(minutes[i] * 60)} ${y(temp)}`).join('L')}"/>`;
  steps.forEach((step, i) => {
    for (const isDwell of step.dwell ? [false, true] : [false]) {
      const id = toId({ step: i, isDwell });
      const time = getTime(steps, { step: i, isDwell });
      const what = isDwell ? 'end of dwell' : step.dwell ? 'end of ramp' : 'peak';
      const text = `${describeTemp(step.target)} at ${formatDuration(time)}`;
      html += `<circle class="hit" data-handle="${id}" cx="${x(time)}" cy="${y(step.target)}" r="22" tabindex="0" role="slider"`
        + ` aria-label="Step ${i + 1}, ${what}" aria-valuenow="${showTemp(step.target)}" aria-valuetext="${text}"/>`
        + `<circle class="handle" cx="${x(time)}" cy="${y(step.target)}" r="8"/>`;
      if (active === id) {
        html += `<text class="value" x="${clamp(x(time), left + 60, width - right - 60)}" y="${Math.max(14, y(step.target) - 16)}" text-anchor="middle">${text}</text>`;
      }
    }
  });
  const focused = (document.activeElement as SVGElement | null)?.dataset?.handle;
  svg.innerHTML = html;
  if (focused) svg.querySelector<SVGElement>(`[data-handle="${focused}"]`)?.focus({ preventScroll: true });
  get('editorSummary').textContent = `${formatDuration(minutes[minutes.length - 1] * 60)}, up to ${describeTemp(Math.max(...steps.map(step => step.target)))}`;
}

function initGraph() {
  const svg = get('editorGraph');
  svg.addEventListener('pointerdown', event => {
    const id = (event.target as SVGElement).dataset.handle;
    if (!id || !draft) return;
    event.preventDefault();
    svg.setPointerCapture(event.pointerId);
    active = id;
    drag = { handle: fromId(id), steps: draft.steps.map(step => ({ ...step })), x: event.clientX, y: event.clientY, isTimeMoved: false, isTempMoved: false };
    drawGraph();
  });
  svg.addEventListener('pointermove', event => {
    if (!drag || !scale || !draft) return;
    const [dx, dy] = [event.clientX - drag.x, event.clientY - drag.y];
    // A small wobble in the other direction isn't meant
    drag.isTimeMoved ||= Math.abs(dx) > 8;
    drag.isTempMoved ||= Math.abs(dy) > 8;
    const { unit } = draft;
    const time = getTime(drag.steps, drag.handle);
    const { target } = drag.steps[drag.handle.step];
    const snap = scale.maxTime > 130 * 60 ? 300 : 60;
    const newTime = drag.isTimeMoved ? Math.round((time + scale.toTime(dx)) / snap) * snap : time;
    const newTarget = drag.isTempMoved ? toCelsius(Math.round((fromCelsius(target, unit) + scale.toTemp(dy)) / 5) * 5, unit) : target;
    draft.steps = movePoint(drag.steps, drag.handle, newTime, newTarget);
    showSteps();
  });
  const end = () => {
    if (!drag) return;
    drag = null;
    active = '';
    drawGraph();
  };
  svg.addEventListener('pointerup', end);
  svg.addEventListener('pointercancel', end);
  svg.addEventListener('keydown', event => {
    const id = (event.target as SVGElement).dataset.handle;
    const change = ({ ArrowLeft: [-300, 0], ArrowRight: [300, 0], ArrowUp: [0, 5], ArrowDown: [0, -5] } as Record<string, number[]>)[event.key];
    if (!id || !change || !draft) return;
    event.preventDefault();
    const handle = fromId(id);
    active = id;
    const target = change[1] ? toCelsius(fromCelsius(draft.steps[handle.step].target, draft.unit) + change[1], draft.unit) : draft.steps[handle.step].target;
    draft.steps = movePoint(draft.steps, handle, getTime(draft.steps, handle) + change[0], target);
    showSteps();
  });
  svg.addEventListener('focusout', () => {
    if (drag) return;
    active = '';
  });
  new ResizeObserver(() => drawGraph()).observe(svg);
}

export function initEditor() {
  initGraph();
  get('editorForm').addEventListener('input', () => check());
  get('editorForm').addEventListener('submit', event => event.preventDefault());
  get('editorSteps').addEventListener('click', event => {
    const button = (event.target as HTMLElement).closest('button');
    if (!button || !draft) return;
    if (button.dataset.remove) draft.steps.splice(Number(button.dataset.remove), 1);
    let focus = '';
    if (button.dataset.move) {
      const [from, by] = button.dataset.move.split(',').map(Number);
      draft.steps.splice(from + by, 0, ...draft.steps.splice(from, 1));
      focus = `[data-move="${from + by},${by}"]:enabled, [data-move="${from + by},${-by}"]`;
    }
    showSteps();
    if (focus) get('editorSteps').querySelector<HTMLElement>(focus)?.focus();
  });
  get('editorAdd').addEventListener('click', () => {
    if (!draft) return;
    draft.steps.push({ target: draft.steps[draft.steps.length - 1].target, ramp: 3600, dwell: 1800 });
    showSteps();
    input(`step${draft.steps.length - 1}_target`).focus();
  });
  const upload = input('profileUpload');
  upload.addEventListener('change', () => {
    const file = upload.files?.[0];
    if (file) void uploadProfile(file).finally(() => { upload.value = ''; });
  });
  // Closing the page would lose the changes
  window.addEventListener('beforeunload', event => {
    if (draft && window.location.hash === '#/editor' && getSnapshot() !== savedText) event.preventDefault();
  });
}
