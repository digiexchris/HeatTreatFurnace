// Logs view

import { ws } from '../state.js';
import { escapeHtml, escapeJs, getErrorMessage, NOT_CONNECTED } from '../utils.js';
import { say } from '../equipment.js';
import {
  encodeListLogsRequest,
  encodeGetLogRequest,
  sendRequest,
  DecodedLogListResponse,
  DecodedLogContentResponse,
} from '../flatbuffers.js';

export async function loadLogsList() {
  const tbody = document.getElementById('logsTableBody');
  if (!tbody) return;
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      tbody.innerHTML = `<tr><td colspan="3" style="color:var(--text-muted)">${say(NOT_CONNECTED)}</td></tr>`;
      return;
    }
    const resp = await sendRequest(ws, encodeListLogsRequest()) as DecodedLogListResponse;
    if (!resp.logs.length) {
      tbody.innerHTML = '<tr><td colspan="3" style="color:var(--text-muted)">No logs yet</td></tr>';
      return;
    }
    tbody.innerHTML = resp.logs.map((f) => `
          <tr>
            <td>${escapeHtml(f.name)}</td>
            <td>${Math.max(1, Math.round(f.size / 1024))} kB</td>
            <td class="actions">
              <button class="btn-small" onclick="viewLog('${escapeJs(f.name)}')">View</button>
              <button class="btn-small" onclick="downloadLog('${escapeJs(f.name)}')">Download</button>
            </td>
          </tr>
        `).join('');
  } catch (err) {
    tbody.innerHTML = `<tr><td colspan="3" style="color:var(--error)">${getErrorMessage(err)}</td></tr>`;
  }
}

async function readLog(name: string): Promise<string> {
  if (!ws || ws.readyState !== WebSocket.OPEN) throw new Error(say(NOT_CONNECTED));
  let text = '';
  let isDone = false;
  while (!isDone) {
    // It comes in parts. Logs are plain ASCII, so characters are bytes
    const part = await sendRequest(ws, encodeGetLogRequest(name, text.length)) as DecodedLogContentResponse;
    text += part.content;
    isDone = text.length >= part.size || part.content.length === 0;
  }
  return text;
}

export async function viewLog(name: string) {
  try {
    const text = await readLog(name);
    window.alert(text.slice(0, 2000) + (text.length > 2000 ? '\n...(truncated)' : ''));
  } catch (err) {
    window.alert('Error: ' + getErrorMessage(err));
  }
}

export async function downloadLog(name: string) {
  try {
    const url = URL.createObjectURL(new Blob([await readLog(name)], { type: 'text/csv' }));
    const link = document.createElement('a');
    link.href = url;
    link.download = name;
    link.click();
    URL.revokeObjectURL(url);
  } catch (err) {
    window.alert('Error: ' + getErrorMessage(err));
  }
}
