// System page: what each part of the furnace is doing, its recent readings, and tools

import { getSavedAddress } from '../address.js';
import { boardTemps, pulses } from '../chart/recent.js';
import { getNowSeconds } from '../chart/dashboard.js';
import { drawPlot, findStep } from '../chart/plot.js';
import { chartData, isOnline, preferences, state, ws, wsLogEnabled, setWsLogEnabled } from '../state.js';
import { isActive } from '../types/state.js';
import { icon } from '../ui/statusbar.js';
import { escapeHtml, formatDuration, getErrorMessage } from '../utils.js';
import { say } from '../equipment.js';
import { ask } from '../ui/ask.js';
import { formatTemp, formatTick, getTempTicks } from '../units.js';
import { fetchPreferences } from './preferences.js';
import {
  encodeGetDebugInfoRequest,
  sendRequest,
  DecodedDebugInfoResponse,
} from '../flatbuffers.js';

const MINUTE = 60;
const HOUR = 3600;
const REFRESH = 10_000; // Milliseconds
/** Set while an update is under way, to when it was uploaded and the version before it */
const UPDATING_FROM = 'updatingFrom';

type Status = 'good' | 'bad' | 'quiet';
type Details = Record<string, string | number | undefined>;

let details: Details = {};
let detailsTime = 0;
let isLoading = false;

export async function fetchDetails(): Promise<Details> {
  if (!ws || ws.readyState !== WebSocket.OPEN) throw new Error('Not connected');
  const resp = await sendRequest(ws, encodeGetDebugInfoRequest()) as DecodedDebugInfoResponse;
  return JSON.parse(resp.json);
}

function isShown(): boolean {
  return document.getElementById('view-system')?.classList.contains('active') ?? false;
}

export function loadSystem() {
  detailsTime = 0;
  refreshSystem();
}

/** Called with every reading */
export function refreshSystem() {
  const isUpdating = window.sessionStorage.getItem(UPDATING_FROM) !== null;
  if (!isShown() && !isUpdating) return;
  if (!isLoading && isOnline && Date.now() - detailsTime > (isUpdating ? 1000 : REFRESH)) void loadDetails();
  if (isShown()) {
    showStatuses();
    drawPlots();
  }
}

async function loadDetails() {
  isLoading = true;
  try {
    if (!preferences.Supply_Voltage && ws) await fetchPreferences(ws);
    details = await fetchDetails();
    showUpdateResult(String(details.VERSION ?? ''), Number(details.UPTIME_S ?? 0));
    showStatuses();
  } catch {
    // Tried again soon. The banner says so if the connection is lost
  }
  detailsTime = Date.now();
  isLoading = false;
}

function row(name: string, status: Status, text: string): string {
  const icons = { good: 'ok', bad: 'warn', quiet: 'off' };
  return `<li class="${status}">${icon(icons[status])}<span>${name}</span><strong>${escapeHtml(text)}</strong></li>`;
}

function describeSsr(isHeating: boolean): [Status, string] {
  if (state.fault_code === 301) return ['bad', 'Stuck on'];
  if (state.fault_code === 302) return ['bad', 'No current when switched on'];
  if (isHeating) return ['good', `Switching, on for ${state.heat_percent}% of the time`];
  return ['quiet', 'Off'];
}

function describeThermocouple(codes: number[]): [Status, string] {
  return codes.includes(state.fault_code) ? ['bad', 'Not working'] : ['good', 'Working'];
}

function describeK1(): [Status, string] {
  if (state.fault_code === 401) return ['bad', "Didn't close"];
  if (state.fault_code === 304 || state.fault_code === 402) return ['bad', 'Stuck closed'];
  if (state.heater_contactor_closed) return ['good', 'Closed'];
  return ['quiet', state.lid_open ? 'Open, because the lid is open' : 'Open, not heating'];
}

function describeK2(): [Status, string] {
  if (state.fault_code === 403) return ['bad', 'Stuck closed'];
  return state.main_contactor_closed ? ['good', 'Closed, main power is on'] : ['bad', 'Open, main power is off'];
}

function describeSensor(): [Status, string] {
  if (state.fault_code === 305) return ['bad', 'Reads current when there is none'];
  return state.current_calibrated ? ['good', 'Calibrated'] : ['quiet', 'Not calibrated. See Preferences'];
}

function describeSpace(): string | null {
  const total = Number(details.TOTAL_KB ?? 0);
  return total ? `${Math.round((total - Number(details.USED_KB ?? 0)) / total * 100)}% of ${total} kB` : null;
}

function describeClock(): string {
  if (state.time_source === 2) return 'Set from the internet';
  return state.time_source === 1 ? 'Set by a browser. No internet time' : 'Not set';
}

function describeUptime(): string | null {
  if (details.UPTIME_S === undefined) return null;
  const seconds = Number(details.UPTIME_S);
  const days = Math.floor(seconds / 86400);
  return (days ? `${days} ${days === 1 ? 'day' : 'days'} ` : '') + formatDuration(seconds % 86400);
}

function showStatuses() {
  const isHeating = isActive(state) && state.heater_contactor_closed;
  const lid: [Status, string] = state.lid_open ? ['bad', 'Open'] : ['good', 'Closed'];
  setHtml('powerStatus', [
    row('Main contactor (K2)', ...describeK2()),
    row('Heater contactor (K1)', ...describeK1()),
    row('SSR', ...describeSsr(isHeating)),
    state.lid_switch_fitted ? row('Lid', ...lid) : '',
    row(say('Furnace thermocouple'), ...describeThermocouple([201, 203])),
    row('Case thermocouple', ...describeThermocouple([202, 204])),
    row('Current sensor', ...describeSensor()),
    details.WATCHDOG ? row('Watchdog', details.WATCHDOG === 'ok' ? 'good' : 'bad', details.WATCHDOG === 'ok' ? 'Working' : 'Tripped') : '',
    state.last_fault_code
      ? row('Last fault', state.fault_code ? 'bad' : 'quiet', `Error ${state.last_fault_code}${state.fault_code ? '' : ', cleared'}`)
      : row('Last fault', 'good', 'None since startup'),
  ].join(''));

  // The furnace leaves out what it can't tell
  const rows: [string, string | number | null | undefined][] = [
    ['Wi-Fi', details.WIFI], ['IP address', details.IP_ADDRESS], ['Clock', describeClock()], ['Firmware', details.VERSION],
    ['Running for', describeUptime()], ['Storage free', describeSpace()],
    ['Memory free', details.FREE_HEAP ? `${Math.round(Number(details.FREE_HEAP) / 1024)} kB` : null],
  ];
  setHtml('controllerStatus', rows.filter(([, value]) => value).map(([name, value]) => row(name, 'good', String(value))).join(''));

  const technical: [string, string][] = [
    ['Chip', 'CHIP_MODEL'], ['Chip revision', 'CHIP_REV'], ['Cores', 'CHIP_CORES'], ['CPU speed, MHz', 'CPU_FREQ'], ['ESP-IDF version', 'SDK_VERSION'],
    ['MAC address', 'MAC_ADDRESS'], ['Least memory free since startup, bytes', 'SMALLEST_HEAP'], ['Largest free block, bytes', 'LARGEST_HEAP'],
  ];
  const known = technical.filter(([, key]) => details[key] !== undefined);
  document.getElementById('technicalDetails')?.toggleAttribute('hidden', !known.length);
  setHtml('technicalStatus', known.map(([name, key]) => row(name, 'quiet', String(details[key]))).join(''));
}

function setHtml(id: string, html: string) {
  const element = document.getElementById(id);
  // Only when it changes, so that text can be selected
  if (element && element.innerHTML !== html) element.innerHTML = html;
}

function setText(id: string, text: string) {
  const element = document.getElementById(id);
  if (element && element.textContent !== text) element.textContent = text;
}

type Bar = [number, number, number];

/** Every pulse if they're long enough to see. Otherwise the average, in front of the current while on */
function getPulseBars(now: number): { bars: Bar[]; faintBars: Bar[] } {
  const bars: Bar[] = [];
  const faintBars: Bar[] = [];
  for (const p of pulses) {
    const start = now - (p.end - p.length);
    // A report covers several windows if they're shorter than a second
    if (p.length > 1.5) {
      bars.push([start, start - p.on, p.current]); // The SSR is on at the start of each window
    } else if (p.on > 0) {
      faintBars.push([start, start - p.length, p.current]);
      bars.push([start, start - p.length, p.current * p.on / p.length]);
    }
  }
  return { bars, faintBars };
}

/** Watt-hours in each of the last 60 minutes, oldest first */
function getEnergyPerMinute(now: number, voltage: number): number[] {
  const minutes = new Array<number>(60).fill(0);
  const { timestamps, currents } = chartData;
  for (let i = timestamps.length - 1; i > 0 && timestamps[i] > now - HOUR; i--) {
    const minute = Math.floor((timestamps[i] - (now - HOUR)) / MINUTE);
    const seconds = Math.min(timestamps[i] - timestamps[i - 1], 3 * MINUTE);
    if (minute >= 0 && minute < 60) minutes[minute] += currents[i] * voltage * seconds / HOUR;
  }
  return minutes;
}

function getRange(line: [number, number][], least: number): { top: number; step: number } {
  const highest = Math.max(least, ...line.map(([, value]) => value));
  const step = findStep(highest);
  return { top: Math.ceil(highest * 1.02 / step) * step, step };
}

/** The same height in either unit, with round numbers beside it */
function getTempScale(line: [number, number][], least: number) {
  const range = getRange(line, least);
  return { ...range, ticks: getTempTicks(0, range.top, range.step), format: formatTick };
}

function drawPlots() {
  const now = getNowSeconds();
  const amps = state.element_current || 0;
  const isHeating = isActive(state);
  setText('currentNow', state.fault_code === 301 ? `${amps.toFixed(1)} A, but the SSR should be off`
    : isHeating ? `${amps.toFixed(1)} A while on, for ${state.heat_percent}% of the time` : `${amps.toFixed(1)} A, not heating`);
  const shown = getPulseBars(now);
  const highest = [...shown.bars, ...shown.faintBars].filter(([, to]) => to < MINUTE).map(([, , value]): [number, number] => [0, value]);
  drawPlot('currentPlot', { span: MINUTE, ...shown, ...getRange(highest, 10) });
  document.getElementById('currentKey')?.toggleAttribute('hidden', !shown.faintBars.length);

  const temps: [number, number][] = [];
  for (let i = chartData.timestamps.length - 1; i >= 0 && chartData.timestamps[i] >= now - HOUR; i--) {
    temps.push([now - chartData.timestamps[i], chartData.kilnTemps[i]]);
  }
  setText('tempNow', formatTemp(state.kiln_temp));
  drawPlot('tempPlot', { span: HOUR, line: temps, ...getTempScale(temps, 50) });

  const voltage = Number(preferences.Supply_Voltage) || 0;
  document.getElementById('energySection')?.toggleAttribute('hidden', !voltage || !state.current_calibrated);
  if (voltage && state.current_calibrated) {
    const energy = getEnergyPerMinute(now, voltage);
    const line = energy.map((value, i): [number, number] => [HOUR - (i + 0.5) * MINUTE, value]);
    setText('energyNow', `${Math.round(energy[59])} Wh in the last minute`);
    drawPlot('energyPlot', { span: HOUR, bars: energy.map((value, i): [number, number, number] => [HOUR - i * MINUTE, HOUR - (i + 0.8) * MINUTE, value]), ...getRange(line, 10) });
  }

  const board = boardTemps.map(([time, value]): [number, number] => [now - time, value]);
  setText('boardNow', formatTemp(state.board_temp) + (boardTemps.length && now - boardTemps[0][0] < HOUR - MINUTE ? '. Recorded only while this page is open' : ''));
  drawPlot('boardPlot', { span: HOUR, line: board, isQuiet: true, ...getTempScale(board, 40) });
}

/** After an update, the furnace comes back with a new version */
function showUpdateResult(version: string, uptime: number) {
  const saved = window.sessionStorage.getItem(UPDATING_FROM);
  const status = document.getElementById('firmwareStatus');
  if (saved === null || !status) return;
  const [time, before] = JSON.parse(saved) as [number, string];
  // Until it has restarted, this is still the old firmware
  if (uptime * 1000 > Date.now() - time) return;
  window.sessionStorage.removeItem(UPDATING_FROM);
  status.textContent = before === version
    ? `${say('The furnace')} has restarted, but still has version ${version}.`
    : `Updated from version ${before} to ${version}. Reload this page, in case it has changed too.`;
}

// Message log
export function log(type: string, message: string) {
  if (!wsLogEnabled) return;

  const container = document.getElementById('logContent');
  if (!container) return;

  const time = new Date().toLocaleTimeString('en-GB', { hour12: false });

  const entry = document.createElement('div');
  entry.className = 'log-entry';
  entry.innerHTML = `
        <span class="log-time">${time}</span>
        <span class="log-type ${type}">${type.toUpperCase()}</span>
        <span class="log-message">${escapeHtml(message)}</span>
      `;

  container.insertBefore(entry, container.firstChild);
  while (container.children.length > 200) container.removeChild(container.lastChild as ChildNode);
}

export function toggleWsLog() {
  const checkbox = document.getElementById('wsLogEnabled') as HTMLInputElement | null;
  const container = document.getElementById('wsLogContainer');
  if (!checkbox || !container) return;
  setWsLogEnabled(checkbox.checked);
  container.style.display = wsLogEnabled ? 'flex' : 'none';
  window.localStorage.setItem('wsLogEnabled', String(wsLogEnabled));
}

export function initWsLogState() {
  setWsLogEnabled(window.localStorage.getItem('wsLogEnabled') === 'true');
  const checkbox = document.getElementById('wsLogEnabled') as HTMLInputElement | null;
  const container = document.getElementById('wsLogContainer');
  if (checkbox && container) {
    checkbox.checked = wsLogEnabled;
    container.style.display = wsLogEnabled ? 'flex' : 'none';
  }
}

export function clearLog() {
  const logContent = document.getElementById('logContent');
  if (logContent) {
    logContent.innerHTML = '';
  }
}

// Firmware upload
export async function uploadFirmware() {
  const fileInput = document.getElementById('firmwareFile') as HTMLInputElement | null;
  const status = document.getElementById('firmwareStatus');

  if (!fileInput || !status) return;

  if (!fileInput.files || !fileInput.files.length) {
    status.innerHTML = '<span style="color: var(--error)">Choose a .bin file first.</span>';
    return;
  }

  // Another website's page can't send it, and this furnace may not be the one it was meant for
  if (getSavedAddress()) {
    status.innerHTML = `<span style="color: var(--error)">Open http://${escapeHtml(getSavedAddress())} ${say("to update that furnace's firmware.")}</span>`;
    return;
  }

  const file = fileInput.files[0];
  if (!file.name.endsWith('.bin')) {
    status.innerHTML = '<span style="color: var(--error)">That file doesn\'t end in .bin. Choose another.</span>';
    return;
  }

  if (!await ask('Upload firmware?', `${file.name}, ${(file.size / 1024).toFixed(1)} kB. ${say('The furnace')} restarts when the upload finishes.`, 'Upload')) {
    return;
  }

  status.textContent = 'Uploading...';

  try {
    const before = String((await fetchDetails()).VERSION ?? 'unknown');
    const res = await window.fetch('/update-firmware', {
      method: 'POST',
      headers: { 'Content-Type': 'application/octet-stream' },
      body: file,
    });

    if (res.ok) {
      const data = await res.json();
      window.sessionStorage.setItem(UPDATING_FROM, JSON.stringify([Date.now(), before]));
      status.textContent = say(data.message);
    } else {
      const data = await res.json().catch(() => ({}));
      throw new Error(data.error || `Upload failed: ${res.status}`);
    }
  } catch (err) {
    status.innerHTML = `<span style="color: var(--error)">Error: ${escapeHtml(getErrorMessage(err))}</span>`;
  }
}

