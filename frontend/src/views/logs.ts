// Logs view

import { furnaceNow, state, ws } from '../state.js';
import { escapeHtml, formatDay, formatDuration, formatElapsed, getErrorMessage, NOT_CONNECTED, saveFile } from '../utils.js';
import { showError } from '../ui/ask.js';
import { formatTemp, onUnitChange } from '../units.js';
import { isActive } from '../types/state.js';
import { toLocal, waitForClock } from '../clock.js';
import type { Startup } from '../clock.js';
import { fillTimes, parseLog, summarize } from '../log.js';
import type { Log, LogRow } from '../log.js';
import { drawLogChart, removeLogChart } from '../chart/log.js';
import { say } from '../equipment.js';
import {
  encodeListLogsRequest,
  encodeGetLogRequest,
  sendRequest,
  DecodedLogListResponse,
  DecodedLogContentResponse,
} from '../flatbuffers.js';

function formatClock(ms: number): string {
  return new Date(ms).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
}

function describeStart(start: string): string {
  const ms = toLocal(Date.parse(start) || 0);
  if (!ms) return 'Date unknown';
  const text = `${formatDay(ms, furnaceNow ?? Date.now())}, ${formatClock(ms)}`;
  return text[0].toUpperCase() + text.slice(1);
}

export async function loadLogsList() {
  const tbody = document.getElementById('logsTableBody');
  if (!tbody) return;
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      tbody.innerHTML = `<tr><td colspan="4" style="color:var(--text-muted)">${say(NOT_CONNECTED)}</td></tr>`;
      return;
    }
    const resp = await sendRequest(ws, encodeListLogsRequest()) as DecodedLogListResponse;
    if (!resp.logs.length) {
      tbody.innerHTML = '<tr><td colspan="4" style="color:var(--text-muted)">No logs yet</td></tr>';
      return;
    }
    tbody.innerHTML = resp.logs.map((f) => `
          <tr>
            <td>${escapeHtml(f.name)}</td>
            <td data-label="Started">${describeStart(f.start)}</td>
            <td>${Math.max(1, Math.round(f.size / 1024))} kB</td>
            <td class="actions">
              <button class="btn-small" data-view-log="${escapeHtml(f.name)}">View Chart</button>
              <button class="btn-small" data-download-log="${escapeHtml(f.name)}">Download</button>
            </td>
          </tr>
        `).join('');
  } catch (err) {
    tbody.innerHTML = `<tr><td colspan="4" style="color:var(--error)">${getErrorMessage(err)}</td></tr>`;
  }
}

async function readLog(name: string): Promise<{ text: string; startups: Startup[] }> {
  if (!ws || ws.readyState !== WebSocket.OPEN) throw new Error(say(NOT_CONNECTED));
  let text = '';
  let startups: Startup[] = [];
  let isDone = false;
  while (!isDone) {
    // It comes in parts. Logs are plain ASCII, so characters are bytes
    const part = await sendRequest(ws, encodeGetLogRequest(name, text.length)) as DecodedLogContentResponse;
    text += part.content;
    startups = part.startups;
    isDone = text.length >= part.size || part.content.length === 0;
  }
  await waitForClock();
  return { text, startups };
}

/** Such as "hardening" from 00012_hardening.csv */
function getTitle(name: string): string {
  return name.replace(/^\d+_/, '').replace(/\.csv$/, '');
}

function getResult(end: string, last: LogRow, isDated: boolean): string {
  if (end === 'completed') return 'Completed';
  if (end === 'lid open') return 'Paused';
  if (end.startsWith('fault')) return `Fault ${end.slice(6)}`;
  if (end !== '') return 'Stopped';
  // Rows are written every 5 minutes
  const isRecent = isDated && (furnaceNow ?? Date.now()) / 1000 - last.time < 600;
  return isActive(state) && isRecent ? 'Running' : 'Cut off';
}

let shown: { name: string; log: Log } | null = null;

const get = (id: string) => document.getElementById(id)!;

/** Shows the log named in the page's address */
export async function loadLog() {
  const name = decodeURIComponent(window.location.hash.split('/').slice(2).join('/'));
  shown = null;
  removeLogChart();
  showError('logError', '');
  get('logTitle').textContent = getTitle(name);
  get('logWhen').textContent = 'Loading...';
  get('logDetails').hidden = true;
  get('logCards').innerHTML = '';
  try {
    const { text, startups } = await readLog(name);
    const log = parseLog(text, startups);
    // Another log may have been opened meanwhile
    if (get('view-log').classList.contains('active') && window.location.hash.endsWith(encodeURIComponent(name))) {
      shown = { name, log };
      showLog();
    }
  } catch (err) {
    get('logWhen').textContent = '';
    showError('logError', `${getTitle(name)} can't be shown`, getErrorMessage(err));
  }
}

function showLog() {
  if (!shown) return;
  const { rows, isDated, joins } = shown.log;
  const last = rows[rows.length - 1];
  const summary = summarize(shown.log);
  const result = getResult(summary.end, last, isDated);
  const now = furnaceNow ?? Date.now();
  // Without a date, times are counted from the start
  const clock = (time: number) => isDated ? formatClock(time * 1000) : formatElapsed(time);
  const day = (time: number) => formatDay(time * 1000, now);
  const [from, to] = [rows[0].time, last.time];
  const end = result === 'Running' ? 'now' : `${day(to) === day(from) ? '' : `${day(to)}, `}${clock(to)}`;
  const start = isDated ? `${day(from)}, ${clock(from)} to ${end}` : 'Date unknown. Times are counted from the start';

  if (summary.isManual) get('logTitle').textContent = 'Manual hold';
  get('logWhen').textContent = start[0].toUpperCase() + start.slice(1);
  const energy = summary.energyKwh;
  get('logCards').innerHTML = [
    ['Result', result, result === 'Cut off' ? 'The log ends without a stop, such as after a power cut' : ''],
    ['Run Time', formatDuration(summary.duration), ''],
    ['Highest', Number.isFinite(summary.highest) ? formatTemp(summary.highest) : '--', ''],
    ['Energy', energy === null ? 'Not known' : `${energy.toFixed(energy < 1 ? 2 : 1)} kWh`, ''],
  ].map(([title, value, note]) => `<div><dt>${title}</dt><dd>${value}</dd>${note ? `<dd class="caption">${note}</dd>` : ''}</div>`).join('');
  get('logEvents').innerHTML = summary.events.map((event, i) => `<li><b>${i + 1}</b><span>${clock(event.time)}</span><span>${
    escapeHtml(event.text.replace('{temp}', event.temp === null ? '' : formatTemp(event.temp)))}</span></li>`).join('');
  get('logPlanName').textContent = summary.isManual ? 'Target' : 'Profile';
  get('logWaitKey').hidden = !rows.some(row => row.isWaiting);
  get('logDetails').hidden = false;
  drawLogChart(get('logChart'), rows, summary.events, joins, clock);
}

onUnitChange(showLog);

export function initLogs() {
  document.addEventListener('click', event => {
    const { viewLog, downloadLog } = (event.target as HTMLElement).dataset;
    if (viewLog) window.location.hash = `#/log/${encodeURIComponent(viewLog)}`;
    if (downloadLog) void saveLog(downloadLog, 'logsError');
  });
  get('logDownload').addEventListener('click', () => {
    if (shown) void saveLog(shown.name, 'logError');
  });
}

/** With the times filled in, in UTC, and the date in the name. A damaged log stays as it is */
function getDownload(name: string, text: string, startups: Startup[]): [name: string, text: string] {
  try {
    const { rows, isDated } = parseLog(text, startups);
    const date = isDated ? `${new Date(rows[0].time * 1000).toISOString().slice(0, 10)}_` : '';
    return [name.replace(/^(\d+_)?/, number => number + date), fillTimes(text, startups)];
  } catch {
    return [name, text];
  }
}

async function saveLog(name: string, errorId: string) {
  showError(errorId, '');
  try {
    const { text, startups } = await readLog(name);
    saveFile(...getDownload(name, text, startups), 'text/csv');
  } catch (err) {
    showError(errorId, `${name} wasn't downloaded`, getErrorMessage(err));
  }
}
