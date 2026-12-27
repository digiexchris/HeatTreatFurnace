// Profiles view

import { ws, isLoadAllowed, previewCache, furnaceNow } from '../state.js';
import { escapeHtml, escapeJs, escapeAttr, getErrorMessage, describeLastRun, formatLastRun } from '../utils.js';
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
      opt.textContent = f.name;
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
      tbody.innerHTML = '<tr><td colspan="4" style="color:var(--text-muted)">Not connected</td></tr>';
      return;
    }
    const resp = await sendRequest(ws, encodeListProfilesRequest()) as DecodedProfileListResponse;
    const disableAttr = !isLoadAllowed ? ' disabled' : '';
    tbody.innerHTML = resp.profiles.map((f) => {
      const attrName = escapeAttr(f.name);
      const jsName = escapeJs(f.name);
      const when = f.lastRun ? describeLastRun(f.lastRun, furnaceNow ?? Date.now()) : '';
      const lastRun = f.lastRun ? `${formatLastRun(f.lastRun)}${when ? `<br><span class="caption">${escapeHtml(when)}</span>` : ''}` : 'Not run yet';
      const description = escapeHtml(f.description || 'No description provided.');
      return `
            <tr>
              <td>${escapeHtml(f.name)}</td>
              <td class="size">${f.size} B</td>
              <td>${lastRun}</td>
              <td class="actions">
                <button class="btn-small primary profile-load-btn"${disableAttr} onclick="sendCommand('load', {profile:'${jsName}'})">Load</button>
                <button class="btn-small" onclick="editProfile('${jsName}')">Edit</button>
                <button class="btn-small" onclick="downloadProfile('${jsName}')">Download</button>
                <button class="btn-small danger" onclick="deleteProfile('${jsName}')">Delete</button>
                <button class="btn-small" data-profile="${attrName}" data-preview-action="toggle" onclick="togglePreview(this)">Preview</button>
              </td>
            </tr>
            <tr class="profile-description-row" data-description="${attrName}">
              <td colspan="4">
                <div class="profile-description">${description}</div>
              </td>
            </tr>
            <tr class="profile-preview-row" data-preview="${attrName}">
              <td colspan="4">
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
    tbody.innerHTML = `<tr><td colspan="4" style="color:var(--error)">${getErrorMessage(err)}</td></tr>`;
  }
}

export async function deleteProfile(name: string) {
  if (!window.confirm(`Delete profile "${name}"?`)) return;
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      window.alert('Not connected');
      return;
    }
    await sendRequest(ws, encodeDeleteProfileRequest(name));
    previewCache.delete(name);
    void loadProfileList();
    void loadProfileSelect();
  } catch (err) {
    window.alert('Error: ' + getErrorMessage(err));
  }
}

// Re-export togglePreview for global access
export { togglePreview };

