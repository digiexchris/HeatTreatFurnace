// Preferences view

import { ws, preferences, setPreferences } from '../state.js';
import { say } from '../equipment.js';
import { escapeAttr, getErrorMessage, NOT_CONNECTED } from '../utils.js';
import {
  encodeGetPreferencesRequest,
  encodeSavePreferencesRequest,
  sendRequest,
  DecodedPreferencesResponse,
} from '../flatbuffers.js';

export async function fetchPreferences(socket: WebSocket) {
  const resp = await sendRequest(socket, encodeGetPreferencesRequest()) as DecodedPreferencesResponse;
  setPreferences(JSON.parse(resp.json));
}

export async function loadPreferences() {
  const container = document.getElementById('prefsContent');
  if (!container) return;
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      container.innerHTML = `<p style="color:var(--text-muted)">${say(NOT_CONNECTED)}</p>`;
      return;
    }
    await fetchPreferences(ws);

    const sections: Record<string, string[]> = {
      WiFi: ['WiFi_SSID', 'WiFi_Password', 'WiFi_Mode', 'WiFi_Retry_cnt'],
      'HTTP Server': ['Auth_Username', 'Auth_Password', 'HTTP_Local_JS'],
      Time: ['NTP_Server1', 'NTP_Server2', 'NTP_Server3', 'GMT_Offset_sec', 'Daylight_Offset_sec', 'Initial_Date', 'Initial_Time'],
      PID: ['PID_Window', 'PID_Kp', 'PID_Ki', 'PID_Kd', 'PID_Temp_Threshold', 'Profile_Wait', 'PID_Band_Margin', 'PID_Integral_Limit', 'Low_Temp_Threshold', 'Low_Temp_Max_Power'],
      'Runs and Logs': ['Run_Save_Interval', 'Supply_Voltage', 'LOG_Window', 'LOG_Files_Limit'],
      Safety: ['MIN_Temperature', 'MAX_Temperature', 'MAX_Housing_Temperature', 'Thermal_Runaway', 'Alarm_Timeout', 'MAX31855_Error_Grace_Count', 'MAX31855_Error_Window', 'Sensor_Stale_Time'],
      'Power Circuit': ['SSR_Switch_Time', 'Contactor_Settle_Time', 'SSR_Check_Fail_Limit', 'Current_Off_Threshold', 'Current_Min', 'Current_Max', 'Current_Tolerance'],
      Debug: ['DBG_Serial', 'DBG_Syslog', 'DBG_Syslog_Srv', 'DBG_Syslog_Port'],
    };

    // Show everything, including any this page doesn't know about
    const known = new Set(Object.values(sections).flat());
    sections.Other = Object.keys(preferences).filter(key => !known.has(key));
    if (!sections.Other.length) delete sections.Other;

    let html = '';
    for (const [section, keys] of Object.entries(sections)) {
      html += `<div class="prefs-section"><div class="prefs-section-header">${section}</div><div class="prefs-section-content">`;
      for (const key of keys) {
        if (preferences[key] !== undefined) {
          const isPassword = key.includes('Password');
          const type = isPassword ? 'password' : 'text';
          const hint = isPassword ? ' placeholder="Leave empty to keep the current one" autocomplete="new-password"' : '';
          html += `<div class="pref-row">
                <label class="pref-label">${key}</label>
                <div class="pref-input"><input type="${type}" id="pref_${key}" value="${escapeAttr(String(preferences[key]))}"${hint}></div>
              </div>`;
        }
      }
      html += '</div></div>';
    }
    container.innerHTML = html;
  } catch (err) {
    container.innerHTML = `<p style="color:var(--error)">${getErrorMessage(err)}</p>`;
  }
}

export function arePreferencesChanged(): boolean {
  return [...document.querySelectorAll<HTMLInputElement>('[id^="pref_"]')].some(el => el.value !== el.defaultValue);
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

export async function savePreferences() {
  const data: Record<string, string> = {};
  document.querySelectorAll<HTMLInputElement>('[id^="pref_"]').forEach(el => {
    const key = el.id.replace('pref_', '');
    data[key] = el.value;
  });

  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      window.alert(say(NOT_CONNECTED));
      return;
    }
    await sendRequest(ws, encodeSavePreferencesRequest(JSON.stringify(data)));
    window.alert('Preferences saved!');
  } catch (err) {
    window.alert('Error: ' + getErrorMessage(err));
  }
}

