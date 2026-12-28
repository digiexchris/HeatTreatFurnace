// Profiles view

import { toLocal } from '../clock.js';
import { ws, isLoadAllowed, previewCache, furnaceNow } from '../state.js';
import { escapeHtml, escapeJs, escapeAttr, getErrorMessage, describeLastRun, formatDuration, formatLastRun, NOT_CONNECTED, toTitle } from '../utils.js';
import { say } from '../equipment.js';
import { ask, showError } from '../ui/ask.js';
import { formatTemp, onUnitChange } from '../units.js';
import { applyProfileLoadButtons } from '../ui/statusbar.js';
import { togglePreview } from '../chart/preview.js';
import {
  encodeListProfilesRequest,
  encodeDeleteProfileRequest,
  sendRequest,
  DecodedProfileListResponse,
} from '../flatbuffers.js';

export async function loadProfileSelect() {
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      return;
    }
    const resp = await sendRequest(ws, encodeListProfilesRequest()) as DecodedProfileListResponse;
    const select = document.getElementById('profileSelect') as HTMLSelectElement | null;
    if (!select) return;
    select.innerHTML = '<option value="">Choose a profile...</option>';
    resp.profiles.forEach((f) => {
      const opt = document.createElement('option');
      opt.value = f.name;
      opt.textContent = toTitle(f.name);
      select.appendChild(opt);
    });
  } catch (err) {
    console.warn('Failed to load profiles:', getErrorMessage(err));
  }
}

export async function loadProfileList() {
  const tbody = document.getElementById('profilesTableBody');
  if (!tbody) return;
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      tbody.innerHTML = `<tr><td colspan="5" style="color:var(--text-muted)">${say(NOT_CONNECTED)}</td></tr>`;
      return;
    }
    const resp = await sendRequest(ws, encodeListProfilesRequest()) as DecodedProfileListResponse;
    const disableAttr = !isLoadAllowed ? ' disabled' : '';
    tbody.innerHTML = resp.profiles.map((f) => {
      const attrName = escapeAttr(f.name);
      const jsName = escapeJs(f.name);
      const when = f.lastRun ? describeLastRun({ ...f.lastRun, endMs: toLocal(f.lastRun.endMs) }, furnaceNow ?? Date.now()) : '';
      const lastRun = f.lastRun ? `${formatLastRun(f.lastRun)}${when ? `<br><span class="caption">${escapeHtml(when)}</span>` : ''}` : 'Not run yet';
      const description = escapeHtml(f.description || 'No description provided.');
      return `
            <tr>
              <td>${escapeHtml(toTitle(f.name))}</td>
              <td data-label="Total time">${f.lengthS ? formatDuration(f.lengthS) : '--'}</td>
              <td data-label="Highest" data-temp="${f.lengthS ? f.highestTemp : ''}">${f.lengthS ? formatTemp(f.highestTemp) : '--'}</td>
              <td data-label="Last run">${lastRun}</td>
              <td class="actions">
                <button class="btn-small primary profile-load-btn"${disableAttr} onclick="sendCommand('load', {profile:'${jsName}'})">Load</button>
                <button class="btn-small" onclick="editProfile('${jsName}')">Edit</button>
                <button class="btn-small" onclick="downloadProfile('${jsName}')">Download</button>
                <button class="btn-small" data-profile="${attrName}" data-preview-action="toggle" onclick="togglePreview(this)">Preview</button>
                <button class="btn-small danger" onclick="deleteProfile('${jsName}')">Delete</button>
              </td>
            </tr>
            <tr class="profile-description-row" data-description="${attrName}" hidden>
              <td colspan="5">
                <div class="profile-description">${description}</div>
              </td>
            </tr>
            <tr class="profile-preview-row" data-preview="${attrName}" hidden>
              <td colspan="5">
                <div class="profile-preview">
                  <div class="profile-preview-header">
                    <span>Profile Preview</span>
                    <button class="btn-small" data-profile="${attrName}" data-preview-action="close" onclick="togglePreview(this)">Close</button>
                  </div>
                  <div class="profile-preview-chart" id="preview-chart-${attrName}"></div>
                </div>
              </td>
            </tr>
          `;
    }).join('');
    applyProfileLoadButtons();
  } catch (err) {
    tbody.innerHTML = `<tr><td colspan="5" style="color:var(--error)">${getErrorMessage(err)}</td></tr>`;
  }
}

onUnitChange(() => {
  document.querySelectorAll<HTMLElement>('#profilesTableBody [data-temp]').forEach(cell => {
    if (cell.dataset.temp) cell.textContent = formatTemp(Number(cell.dataset.temp));
  });
});

export async function deleteProfile(name: string) {
  showError('profilesError', '');
  if (!await ask(`Delete ${toTitle(name)}?`, "This can't be undone.", 'Delete', true)) return;
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) throw new Error(say(NOT_CONNECTED));
    await sendRequest(ws, encodeDeleteProfileRequest(name));
    previewCache.delete(name);
    void loadProfileList();
    void loadProfileSelect();
  } catch (err) {
    showError('profilesError', `${toTitle(name)} wasn't deleted`, getErrorMessage(err));
  }
}

// Re-export togglePreview for global access
export { togglePreview };

