// Profiles view

import { ws, editorState, setEditorState, isLoadAllowed, previewCache, furnaceNow } from '../state.js';
import { escapeHtml, escapeJs, escapeAttr, getErrorMessage, describeLastRun, formatLastRun } from '../utils.js';
import { applyProfileLoadButtons } from '../ui/statusbar.js';
import { togglePreview } from '../chart/preview.js';
import {
  encodeListProfilesRequest,
  encodeGetProfileRequest,
  encodeSaveProfileRequest,
  encodeDeleteProfileRequest,
  sendRequest,
  DecodedProfileListResponse,
  DecodedProfileContentResponse,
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

export function createProfile() {
  const name = window.prompt('Profile name (e.g., my_profile.json):');
  if (!name) return;
  void editProfile(name, true);
}

export async function editProfile(name: string, isNew = false) {
  setEditorState({ filename: name, isNew, savedContent: '' });

  const textarea = document.getElementById('editorContent') as HTMLTextAreaElement | null;
  const filenameEl = document.getElementById('editorFilename');
  if (!textarea || !filenameEl) return;
  filenameEl.textContent = isNew ? `New: ${name}` : name;

  if (isNew) {
    textarea.value = '{\n  "description": "Profile description",\n  "segments": [\n    {\n      "target": 500,\n      "ramp_time": { "hours": 1, "minutes": 0, "seconds": 0 },\n      "dwell_time": { "hours": 0, "minutes": 30, "seconds": 0 }\n    }\n  ]\n}';
  } else {
    try {
      if (!ws || ws.readyState !== WebSocket.OPEN) {
        window.alert('Not connected');
        return;
      }
      const resp = await sendRequest(ws, encodeGetProfileRequest(name)) as DecodedProfileContentResponse;
      textarea.value = resp.content;
    } catch (err) {
      window.alert('Error loading profile: ' + getErrorMessage(err));
      return;
    }
  }

  // As the browser stores it, with its own line endings
  setEditorState({ filename: name, isNew, savedContent: isNew ? '' : textarea.value });
  updateEditorStatus();
  window.location.hash = '#/editor';
  textarea.focus();
}

function validateProfileJson(content: string): { valid: boolean; error?: string } {
  try {
    const profile = JSON.parse(content);
    
    if (typeof profile !== 'object' || profile === null) {
      return { valid: false, error: 'Profile must be a JSON object' };
    }
    
    if (!Array.isArray(profile.segments)) {
      return { valid: false, error: 'Profile must have a "segments" array' };
    }
    
    if (profile.segments.length === 0) {
      return { valid: false, error: 'Profile must have at least one segment' };
    }
    
    for (let i = 0; i < profile.segments.length; i++) {
      const seg = profile.segments[i];
      const segNum = i + 1;
      
      if (typeof seg.target !== 'number') {
        return { valid: false, error: `Segment ${segNum}: "target" must be a number` };
      }
      
      if (!seg.ramp_time || typeof seg.ramp_time !== 'object') {
        return { valid: false, error: `Segment ${segNum}: "ramp_time" must be an object` };
      }
      
      if (!seg.dwell_time || typeof seg.dwell_time !== 'object') {
        return { valid: false, error: `Segment ${segNum}: "dwell_time" must be an object` };
      }
    }
    
    return { valid: true };
  } catch (e) {
    return { valid: false, error: `Invalid JSON: ${e instanceof Error ? e.message : 'parse error'}` };
  }
}

export async function saveProfile() {
  const textarea = document.getElementById('editorContent') as HTMLTextAreaElement | null;
  if (!textarea) return;
  const content = textarea.value;
  const name = editorState.filename;

  if (!name) {
    window.alert('No filename set');
    return;
  }

  if (content.length > 10240) {
    window.alert('File too large (max 10KB)');
    return;
  }

  // Validate JSON structure
  const validation = validateProfileJson(content);
  if (!validation.valid) {
    window.alert(`Invalid profile: ${validation.error}`);
    return;
  }

  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      window.alert('Not connected');
      return;
    }
    await sendRequest(ws, encodeSaveProfileRequest(name, content));
    previewCache.delete(name);
    void loadProfileSelect();
    window.location.hash = '#/profiles';
  } catch (err) {
    window.alert('Error saving: ' + getErrorMessage(err));
  }
}

export function cancelEdit() {
  const textarea = document.getElementById('editorContent') as HTMLTextAreaElement | null;
  const content = textarea ? textarea.value : '';
  if (content !== editorState.savedContent && !window.confirm('Discard changes?')) return;
  window.location.hash = '#/profiles';
}

export function updateEditorStatus() {
  const textarea = document.getElementById('editorContent') as HTMLTextAreaElement | null;
  if (!textarea) return;
  const content = textarea.value;
  const lines = content.split('\n');

  const lineCount = document.getElementById('editorLineCount');
  const byteCount = document.getElementById('editorByteCount');
  if (lineCount) lineCount.textContent = `${lines.length} lines`;
  if (byteCount) byteCount.textContent = `${new Blob([content]).size} bytes`;

  const lineNumbers = document.getElementById('editorLines');
  if (lineNumbers) {
    lineNumbers.textContent = lines.map((_, i) => i + 1).join('\n');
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

export function initEditorListeners() {
  const textarea = document.getElementById('editorContent') as HTMLTextAreaElement | null;
  if (textarea) {
    textarea.addEventListener('input', updateEditorStatus);
    textarea.addEventListener('scroll', () => {
      const lines = document.getElementById('editorLines');
      if (lines) {
        lines.scrollTop = textarea.scrollTop;
      }
    });
  }
}

// Re-export togglePreview for global access
export { togglePreview };

