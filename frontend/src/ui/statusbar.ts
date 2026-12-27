// Status bar and UI updates

import { state, isLoadAllowed, setIsLoadAllowed, isOnline, manualDisconnect, stopPressedAt } from '../state.js';
import { Allowed, formatModeStatus, isPaused, statusClass } from '../types/state.js';
import type { FurnaceState } from '../types/state.js';
import { formatTemp } from '../utils.js';
import { getSavedAddress } from '../address.js';

export function updateUI() {
  const s = state;

  // Status bar
  const statusKiln = document.getElementById('statusKiln');
  const statusTarget = document.getElementById('statusTarget');
  const statusEnv = document.getElementById('statusEnv');
  const statusHeat = document.getElementById('statusHeat');
  if (statusKiln) statusKiln.textContent = formatTemp(s.kiln_temp);
  const target = s.set_temp > 0 ? formatTemp(s.set_temp) : '--';
  if (statusTarget) statusTarget.textContent = target;
  if (statusEnv) statusEnv.textContent = formatTemp(s.env_temp);
  if (statusHeat) statusHeat.textContent = `${s.heat_percent || 0}%`;

  const badge = document.getElementById('statusBadge');
  if (badge) {
    badge.textContent = formatModeStatus(s);
    badge.className = 'profile-status ' + statusClass(s);
  }

  // Dashboard
  const dashKiln = document.getElementById('dashKiln');
  const dashTarget = document.getElementById('dashTarget');
  const dashEnv = document.getElementById('dashEnv');
  const dashCase = document.getElementById('dashCase');
  const dashStatus = document.getElementById('dashStatus');
  const dashProfile = document.getElementById('dashProfile');
  const dashStep = document.getElementById('dashStep');
  const dashHeat = document.getElementById('dashHeat');
  const dashStart = document.getElementById('dashStart');
  const dashEnd = document.getElementById('dashEnd');
  const dashTime = document.getElementById('dashTime');
  const dashCurrent = document.getElementById('dashCurrent');
  const dashChange = document.getElementById('dashChange');

  if (dashKiln) dashKiln.textContent = formatTemp(s.kiln_temp);
  if (dashTarget) dashTarget.textContent = target;
  if (dashEnv) dashEnv.textContent = formatTemp(s.env_temp);
  if (dashCase) dashCase.textContent = formatTemp(s.case_temp);
  if (dashStatus) dashStatus.textContent = formatModeStatus(s) || '--';
  if (dashProfile) dashProfile.textContent = s.profile_name || '--';
  if (dashStep) dashStep.textContent = s.step || '--';
  if (dashHeat) dashHeat.textContent = `${s.heat_percent || 0}%`;
  if (dashCurrent) dashCurrent.textContent = `${(s.element_current || 0).toFixed(1)} A`;
  const dashEnergy = document.getElementById('dashEnergy');
  if (dashEnergy) dashEnergy.textContent = `${(s.energy_kwh || 0).toFixed(2)} kWh`;
  if (dashStart) dashStart.textContent = formatTime(s.prog_start);
  if (dashEnd) dashEnd.textContent = formatTime(s.prog_end);
  if (dashTime) dashTime.textContent = formatTime(s.curr_time);
  if (dashChange) dashChange.textContent = `${(s.temp_change || 0).toFixed(1)}°C/h`;

  document.body.classList.remove('offline');
  setHidden('connectionBanner', true);
  updateFaultBanner(s);
  updateControls(s);
  updateModeSelector(s.mode);
}

function setText(id: string, text: string) {
  const el = document.getElementById(id);
  if (el) el.textContent = text;
}

function setHidden(id: string, isHidden: boolean) {
  const el = document.getElementById(id);
  if (el) el.hidden = isHidden;
}

function updateFaultBanner(s: FurnaceState) {
  const isFault = isOnline && s.mode === 1;
  if (isFault) setText('errorMessage', s.error_message || 'Unknown fault');
  setHidden('faultBanner', !isFault);
}

function clockTime(time: Date): string {
  return time.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
}

/** Stays until dismissed, because the user may have walked away since pressing Stop */
export function showStopSent(pressedAt: Date) {
  setText('stopSentMessage', `The Stop you pressed at ${clockTime(pressedAt)} reached the furnace at ${clockTime(new Date())}, when the connection returned.`);
  setHidden('stopSentBanner', false);
}

export function dismissStopSent() {
  setHidden('stopSentBanner', true);
}

// The last readings stay, greyed, because they're still useful after a power cut
export function showOffline(lastReading: Date | null) {
  document.body.classList.add('offline');
  for (const id of ['statusKiln', 'statusTarget', 'statusEnv', 'statusHeat']) setText(id, 'N/A');
  const badge = document.getElementById('statusBadge');
  if (badge) {
    badge.textContent = 'OFFLINE';
    badge.className = 'profile-status error';
  }

  const last = lastReading ? ` Last reading ${clockTime(lastReading)}.` : '';
  setText('connectionTitle', manualDisconnect ? 'Disconnected' : 'Connection lost');
  setText('connectionMessage', (manualDisconnect ? 'Press Connect to connect to the furnace.' : getSavedAddress() ? `Trying ${getSavedAddress()}. Click the connection indicator to change the address.` : 'Reconnecting the web interface.')
    + `${last}${stopPressedAt ? '' : ' To stop the furnace now, press OFF at the furnace.'}`);
  setHidden('bannerConnectBtn', !manualDisconnect);
  setHidden('stopPending', !stopPressedAt);
  setText('stopPendingWhen', manualDisconnect ? 'when you press Connect' : 'as soon as it reconnects');
  setHidden('connectionBanner', false);
  updateFaultBanner(state);
  updateControls(state);
}

function formatTime(time: string | null): string {
  if (!time) return '--';
  return new Date(time).toLocaleString([], { month: 'short', day: 'numeric', hour: '2-digit', minute: '2-digit' });
}

function setEnabled(id: string, isEnabled: boolean) {
  const el = document.getElementById(id) as HTMLButtonElement | HTMLInputElement | HTMLSelectElement | null;
  if (el) el.disabled = !isEnabled;
}

// The furnace says which commands it accepts, so the rules aren't repeated here
function updateControls(s: FurnaceState) {
  const can = (command: number) => isOnline && (s.allowed_commands & command) !== 0;

  setIsLoadAllowed(can(Allowed.Load));
  applyProfileLoadButtons();
  setEnabled('profileSelect', can(Allowed.Load));
  setEnabled('sidebarLoadBtn', can(Allowed.Load));
  setEnabled('sidebarClearBtn', can(Allowed.Unload));
  setEnabled('clearFaultBtn', can(Allowed.ClearFault));
  setEnabled('startBtn', can(Allowed.Start));
  // Pressed while offline, it's sent when the connection returns
  setEnabled('stopBtn', !isOnline || can(Allowed.Stop));
  setEnabled('clampCurrent', can(Allowed.CalibrateCurrent));
  setEnabled('calibrateBtn', can(Allowed.CalibrateCurrent));
  const calibration = document.getElementById('calibrationStatus');
  if (calibration) calibration.textContent = s.current_calibrated ? '' : '(uncalibrated)';
  setEnabled('tempInput', can(Allowed.SetTemp));
  setEnabled('tempSetBtn', can(Allowed.SetTemp));
  setEnabled('modeSelect', can(Allowed.ModeOff | Allowed.ModeProfile | Allowed.ModeManual));
  setEnabled('modeSetBtn', can(Allowed.ModeOff | Allowed.ModeProfile | Allowed.ModeManual));

  document.querySelectorAll<HTMLButtonElement | HTMLInputElement>('#simulatorControls button, #simulatorControls input')
    .forEach(el => { el.disabled = !isOnline; });

  setText('controlHint', isOnline ? getHint(s) : '');
}

// What to do next, naming the buttons in the order to press them
function getHint(s: FurnaceState): string {
  const needs = [s.lid_open ? 'close the lid' : '', s.main_contactor_closed ? '' : 'press ON at the furnace'].filter(Boolean);
  const on = needs.length ? `${needs.join(', ')}, then ` : '';
  const capital = (text: string) => text[0].toUpperCase() + text.slice(1);
  const step = s.step ? ` at step ${s.step}` : '';

  if (s.mode === 1) return 'Fix the fault shown at the top of the page, then press Clear Fault.';
  if (s.is_restored) {
    const mode = s.mode === 2 ? '' : 'set the mode to Profile and ';
    return `Previous run interrupted${step}. ${capital(`${on}${mode}press Start to resume.`)} `
      + `The kiln was ${formatTemp(s.restored_kiln_temp)} and is now ${formatTemp(s.kiln_temp)}.`;
  }
  if (isPaused(s)) {
    if (!s.lid_open) return 'The lid is closed. Heating starts again in a moment.';
    const left = s.pause_left_s >= 60 ? `${Math.ceil(s.pause_left_s / 60)} min` : `${s.pause_left_s} s`;
    return `Paused because the lid is open. Heating starts again by itself when the lid closes. If it stays open, the ${s.mode === 2 ? 'run' : 'hold'} stops in ${left}.`;
  }
  if (s.lid_timed_out) {
    const next = s.mode === 2 ? 'press Start to resume' : 'enter a temperature and press Set';
    return `Stopped because the lid was open for too long. ${capital(`${on}${next}.`)}`;
  }
  if (s.mode === 0) {
    return s.profile_name ? `${s.profile_name} is loaded. Set the mode to Profile to use it.`
      : 'Load a profile, or set the mode to Manual to hold a temperature.';
  }
  if ((s.mode === 2 && s.profile_state === 5) || (s.mode === 3 && s.manual_state === 2)) {
    return `Testing the contactor and SSR${s.self_test_step ? `, step ${s.self_test_step} of 4` : ''}. Heating starts if they pass.`;
  }
  if (s.mode === 3) {
    return s.manual_state === 1 ? 'Holding the temperature. Press Stop to switch the heat off.'
      : capital(`${on}enter a temperature and press Set.`);
  }
  switch (s.profile_state) {
    case 1: return capital(`${on}press Start to run the profile.`);
    case 2: return s.waiting_for_temperature ? 'Waiting for the kiln to get close to its target. The profile continues by itself.' : '';
    case 3: return `Run stopped${step}. ${capital(`${on}press Start to resume.`)}`;
    case 4: return `Profile finished. ${capital(`${on}press Start to run it again, or load another.`)}`;
    default: return 'Load a profile to begin.';
  }
}

let errorTimeout: number | null = null;

export function showCommandError(message: string | null) {
  const el = document.getElementById('commandError');
  if (!el) return;
  el.textContent = message || '';
  if (errorTimeout !== null) window.clearTimeout(errorTimeout);
  errorTimeout = message ? window.setTimeout(() => { el.textContent = ''; }, 10000) : null;
}

export function applyProfileLoadButtons() {
  document.querySelectorAll<HTMLButtonElement>('.profile-load-btn').forEach(btn => {
    btn.disabled = !isLoadAllowed;
    btn.classList.toggle('primary', isLoadAllowed);
  });
}

let shownMode: number | null = null;

// Only follow the furnace when its mode changes, so a choice isn't undone before Set Mode is pressed
function updateModeSelector(mode: number) {
  const select = document.getElementById('modeSelect') as HTMLSelectElement | null;
  if (!select || mode === shownMode) return;
  shownMode = mode;
  const valueMap: Record<number, string> = { 0: 'off', 2: 'profile', 3: 'manual' };
  select.value = valueMap[mode] || '';
}
