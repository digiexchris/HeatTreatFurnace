// Preferences view

import { ws, preferences, setPreferences } from '../state.js';
import { say } from '../equipment.js';
import { formatNumber, fromCelsius, fromCelsiusDegrees, toCelsius, toCelsiusDegrees } from '../profile.js';
import type { Unit } from '../profile.js';
import { getWindowRange, SETTING_GROUPS } from '../settings.js';
import type { Setting } from '../settings.js';
import { getUnit, onUnitChange } from '../units.js';
import { escapeAttr, escapeHtml, getErrorMessage, NOT_CONNECTED } from '../utils.js';
import {
  encodeGetPreferencesRequest,
  encodeSavePreferencesRequest,
  sendRequest,
  DecodedPreferencesResponse,
} from '../flatbuffers.js';

type Input = HTMLInputElement | HTMLSelectElement;

interface Field {
  setting: Setting;
  input: Input;
  /** As the furnace has it, and as it was first shown */
  saved: string;
  shown: string;
}

let fields: Field[] = [];

export async function fetchPreferences(socket: WebSocket) {
  const resp = await sendRequest(socket, encodeGetPreferencesRequest()) as DecodedPreferencesResponse;
  setPreferences(JSON.parse(resp.json));
}

const isTemperature = ({ kind }: Setting) => kind === 'temperature' || kind === 'difference';
const isNumber = (setting: Setting) => setting.kind === 'number' || isTemperature(setting);

/** The furnace's number, as the page shows it */
function toShown(setting: Setting, value: number, unit: Unit): string {
  if (setting.kind === 'temperature') return formatNumber(fromCelsius(value, unit), 2);
  if (setting.kind === 'difference') return formatNumber(fromCelsiusDegrees(value, unit), 2);
  return String(value / (setting.scale ?? 1));
}

function toSaved(setting: Setting, shown: number, unit: Unit): number {
  if (setting.kind === 'temperature') return toCelsius(shown, unit);
  if (setting.kind === 'difference') return toCelsiusDegrees(shown, unit);
  return setting.scale ? Math.round(shown * setting.scale) : shown;
}

function getText({ input }: Field): string {
  return input instanceof HTMLInputElement && input.type === 'checkbox' ? String(Number(input.checked)) : input.value.trim();
}

function setText({ input }: Field, value: string) {
  if (input instanceof HTMLInputElement && input.type === 'checkbox') input.checked = value === '1';
  else input.value = value;
}

const isChanged = (field: Field) => getText(field) !== field.shown;

function parseNumber(value: string): number {
  return /^-?(\d+\.?\d*|\.\d+)$/.test(value) ? Number(value) : NaN;
}

function describeRange(setting: Setting): string {
  if (!isNumber(setting)) return '';
  const { min = 0, max = 0 } = setting;
  const unit = isTemperature(setting) ? `°${getUnit()}` : '';
  const range = max >= 1e9 ? `${min} or more` : `from ${toShown(setting, min, getUnit())} to ${toShown(setting, max, getUnit())}${unit}`;
  return range + (setting.zeroIsOff ? ', or 0 for off' : '') + (setting.canBeEmpty ? ', or leave it empty' : '');
}

/** What the furnace should save, or the problem with what was typed */
function readField(field: Field): { value: string; problem: string } {
  const { setting } = field;
  const shown = getText(field);
  if (!isChanged(field)) return { value: field.saved, problem: '' };
  if (setting.kind === 'text' || setting.kind === 'password') {
    const { length } = new TextEncoder().encode(shown);
    return { value: shown, problem: length > (setting.max ?? 0) ? `Too long. The most is ${setting.max} characters.` : '' };
  }
  if (!isNumber(setting) || (setting.canBeEmpty && shown === '')) return { value: shown, problem: '' };

  const value = toSaved(setting, parseNumber(shown), getUnit());
  const isOff = setting.zeroIsOff === true && value === 0;
  const isInRange = value >= (setting.min ?? 0) && value <= (setting.max ?? 0);
  const isValid = (isInRange || isOff) && (!setting.isWhole || Number.isInteger(value));
  const start = setting.isWhole && !setting.scale ? 'Enter a whole number' : 'Enter a number';
  const range = describeRange(setting);
  return { value: String(value), problem: isValid ? '' : `${start}${range.startsWith('from') ? ' ' : ', '}${range}.` };
}

function getField(name: string): Field | undefined {
  return fields.find(field => field.setting.name === name);
}

/** The recommendation and warning under the PID window */
function showWindowAdvice() {
  const windowField = getField('PID_Window');
  const switchField = getField('SSR_Switch_Time');
  const advice = document.getElementById('windowAdvice');
  const warning = document.getElementById('windowWarning');
  if (!windowField || !switchField || !advice || !warning) return;
  const windowTime = readField(windowField);
  const switchTime = readField(switchField);
  const { min, max } = getWindowRange(Number(switchTime.value));
  const time = Number(windowTime.value);
  advice.textContent = switchTime.problem ? '' : `Recommended for your SSR: ${min < max ? `${min / 1000} to ${max / 1000}` : min / 1000} seconds.`;

  let problem = '';
  if (!windowTime.problem && !switchTime.problem) {
    if (time < min) problem = 'Shorter than recommended. Power is less precise, so the temperature may wander.';
    if (time > max) problem = 'Longer than recommended. The elements cool more between pulses, which shortens their life.';
  }
  warning.hidden = !problem;
  warning.textContent = problem && `⚠ Warning: ${problem}`;
}

function showState() {
  for (const field of fields) {
    const { problem } = readField(field);
    const row = field.input.closest('.pref')!;
    row.classList.toggle('changed', isChanged(field));
    row.querySelector('.pref-changed')!.textContent = isChanged(field) ? 'Changed' : '';
    row.querySelector('.problem')!.textContent = problem;
    field.input.setAttribute('aria-invalid', String(problem !== ''));
  }
  showWindowAdvice();
  const count = fields.filter(isChanged).length;
  const bar = document.getElementById('prefsBar');
  if (bar) bar.hidden = fields.length === 0;
  const discard = document.getElementById('prefsDiscard') as HTMLButtonElement | null;
  if (discard) discard.disabled = count === 0;
  document.getElementById('prefsCount')!.textContent = count ? `${count} unsaved ${count === 1 ? 'change' : 'changes'}` : '';
}

function showStatus(message: string, isError = false) {
  const status = document.getElementById('prefsStatus');
  if (!status) return;
  status.textContent = message;
  status.classList.toggle('problem', isError);
}

/** Everything that depends on the unit or the equipment type */
function showWords() {
  for (const { setting, input } of fields) {
    const row = input.closest('.pref')!;
    const label = say(setting.label) + (isTemperature(setting) ? `, °${getUnit()}` : '');
    const range = describeRange(setting);
    row.querySelector('.pref-name')!.textContent = label;
    row.querySelector('.pref-more')!.setAttribute('aria-label', `About: ${label}`);
    row.querySelector('.pref-help span')!.textContent = `${say(setting.help)}${range ? ` Enter ${range}.` : ''} Setting name: ${setting.name}`;
  }
}

function buildInput(setting: Setting): string {
  const id = `id="pref_${setting.name}" aria-describedby="help_${setting.name} problem_${setting.name}"`;
  if (setting.kind === 'switch') return `<input type="checkbox" role="switch" ${id}>`;
  if (setting.kind === 'choice') return `<select ${id}>${setting.choices!.map((choice, value) => `<option value="${value}">${choice}</option>`).join('')}</select>`;
  if (setting.kind === 'password') return `<input type="password" ${id} placeholder="Leave empty to keep the current one" autocomplete="new-password">`;
  const mode = isNumber(setting) && (setting.min ?? 0) >= 0 ? (setting.isWhole && !setting.scale ? ' inputmode="numeric"' : ' inputmode="decimal"') : '';
  return `<input type="text" ${id}${mode} autocomplete="off"${setting.examples ? ` list="examples_${setting.name}"` : ''}>`;
}

function buildSetting(setting: Setting): string {
  const { name, link } = setting;
  const examples = setting.examples ? `<datalist id="examples_${name}">${setting.examples.map(value => `<option value="${value}"></option>`).join('')}</datalist>` : '';
  const show = setting.kind === 'password' ? `<button type="button" class="btn-small pref-show" data-for="pref_${name}" aria-label="Show ${setting.label}" aria-pressed="false">Show</button>` : '';
  const advice = name === 'PID_Window' ? `<p class="field-note" id="windowAdvice"></p><p class="warning" id="windowWarning" role="status" hidden></p>
    <p class="field-note">The shortest pulse is half a mains cycle, 0.5 × (1 ÷ line frequency): 8.3 ms at 60 Hz, or 10 ms at 50 Hz. For good resolution, make the window at least 5 pulses long. If your SSR switches more slowly than that, use its switching time as the pulse.</p>
    <p class="field-note">Switching the heat can make lights flicker. A longer window makes them flicker more slowly, which may be less annoying. The trade-off is that the elements cool and reheat more in each window, which can shorten their life.</p>` : '';
  return `<div class="pref"><div class="with-help">
      <label${setting.kind === 'switch' ? ' class="switch"' : ''}>${setting.kind === 'switch' ? buildInput(setting) : ''}<span><span class="pref-name"></span> <span class="pref-changed"></span></span>${setting.kind === 'switch' ? '' : buildInput(setting)}</label>
      <button type="button" class="pref-more" aria-expanded="false" aria-controls="help_${name}">?</button>
      <p class="pref-help" id="help_${name}"><span></span>${link ? ` <a href="${escapeAttr(link.url)}" target="_blank" rel="noopener">${link.text}</a>` : ''}</p>
      </div>${show}${examples}<p class="field-note problem" id="problem_${name}"></p>${advice}
    </div>`;
}

function render(container: HTMLElement) {
  const known = new Set(SETTING_GROUPS.flatMap(group => group.settings.map(setting => setting.name)));
  // Show everything, including any this page doesn't know about
  const others: Setting[] = Object.keys(preferences).filter(name => !known.has(name))
    .map(name => ({ name, label: name, help: 'This page has no description of this setting.', kind: 'text', max: 64 }));
  const groups = [...SETTING_GROUPS, { title: 'Other', settings: others, note: undefined }]
    .map(group => ({ ...group, settings: group.settings.filter(setting => preferences[setting.name] !== undefined) }))
    .filter(group => group.settings.length > 0);

  container.innerHTML = groups.map(group => `<section class="card pref-group"><h2>${escapeHtml(group.title)}</h2>
    ${group.note ? `<p class="field-note">${escapeHtml(group.note)}</p>` : ''}${group.settings.map(buildSetting).join('')}</section>`).join('');

  fields = groups.flatMap(group => group.settings).map(setting => {
    const saved = String(preferences[setting.name]);
    const shown = isNumber(setting) && saved !== '' ? toShown(setting, Number(saved), getUnit()) : saved;
    const field = { setting, input: document.getElementById(`pref_${setting.name}`) as Input, saved, shown };
    setText(field, shown);
    return field;
  });
  showWords();
  showState();
}

export async function loadPreferences() {
  const container = document.getElementById('prefsContent');
  if (!container) return;
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      if (fields.length === 0) container.innerHTML = `<p class="caption">${say(NOT_CONNECTED)}</p>`;
      return;
    }
    await fetchPreferences(ws);
    showStatus('');
    render(container);
  } catch (err) {
    fields = [];
    container.innerHTML = `<p class="field-note problem">${escapeHtml(getErrorMessage(err))}</p>`;
  }
}

export function arePreferencesChanged(): boolean {
  return fields.some(isChanged);
}

export function discardPreferences() {
  fields.forEach(field => setText(field, field.shown));
  showStatus('');
  showState();
}

// The saved preferences, without passwords
export function downloadConfig() {
  const text = Object.entries(preferences).filter(([key]) => !key.includes('Password'))
    .map(([key, value]) => `${key} = ${value}\n`).join('');
  const url = URL.createObjectURL(new Blob([text], { type: 'text/plain' }));
  const link = document.createElement('a');
  link.href = url;
  link.download = 'config.conf';
  link.click();
  URL.revokeObjectURL(url);
}

/** The furnace uses the names from its settings file */
function useLabels(message: string): string {
  return fields.reduce((result, { setting }) => result.replace(new RegExp(`\\b${setting.name}\\b`, 'g'), `"${say(setting.label)}"`), message);
}

export async function savePreferences() {
  const changed = fields.filter(isChanged);
  const wrong = changed.filter(field => readField(field).problem);
  if (wrong.length) {
    showStatus(`Not saved. ${wrong.length === 1 ? 'One setting needs' : `${wrong.length} settings need`} correcting.`, true);
    wrong[0].input.focus();
    return;
  }
  if (!changed.length) {
    showStatus('Nothing has changed.');
    return;
  }
  if (!ws || ws.readyState !== WebSocket.OPEN) {
    showStatus(say(NOT_CONNECTED), true);
    return;
  }

  // Only what changed, so that nothing else is rounded or undoes a change made in another browser
  const values = changed.map(field => ({ field, shown: getText(field), value: readField(field).value }));
  try {
    showStatus('Saving...');
    await sendRequest(ws, encodeSavePreferencesRequest(JSON.stringify(Object.fromEntries(values.map(({ field, value }) => [field.setting.name, value])))));
  } catch (err) {
    showStatus(`Not saved. ${useLabels(getErrorMessage(err))}`, true);
    return;
  }
  for (const { field, shown, value } of values) {
    const isPassword = field.setting.kind === 'password';
    if (!isPassword) preferences[field.setting.name] = value;
    if (isPassword && getText(field) === shown) setText(field, '');
    field.saved = isPassword ? '' : value;
    field.shown = isPassword ? '' : shown;
  }
  showStatus('Preferences saved.');
  showState();
}

/** After the equipment type changes */
export function renamePreferences() {
  showWords();
  showState();
}

onUnitChange(before => {
  for (const field of fields.filter(({ setting }) => isTemperature(setting))) {
    const { setting, saved } = field;
    const wasChanged = isChanged(field);
    const typed = parseNumber(getText(field));
    field.shown = toShown(setting, Number(saved), getUnit());
    if (!wasChanged) setText(field, field.shown);
    else if (!Number.isNaN(typed)) setText(field, toShown(setting, toSaved(setting, typed, before), getUnit()));
  }
  if (fields.length) renamePreferences();
});

export function initPreferences() {
  const container = document.getElementById('prefsContent');
  container?.addEventListener('input', () => {
    showStatus('');
    showState();
  });
  container?.addEventListener('click', event => {
    const more = (event.target as Element).closest('.pref-more');
    more?.setAttribute('aria-expanded', String(more.getAttribute('aria-expanded') !== 'true'));
    const button = (event.target as Element).closest<HTMLButtonElement>('.pref-show');
    if (!button) return;
    const input = document.getElementById(button.dataset.for!) as HTMLInputElement;
    const isShown = input.type === 'password';
    input.type = isShown ? 'text' : 'password';
    button.textContent = isShown ? 'Hide' : 'Show';
    button.setAttribute('aria-pressed', String(isShown));
  });
}
