// Status bar and UI updates

import { state, isLoadAllowed, setIsLoadAllowed, isOnline, manualDisconnect, profileCurve, stopPressedAt } from '../state.js';
import { Allowed, formatModeStatus, isActive, isPaused, statusIcon } from '../types/state.js';
import type { FurnaceState } from '../types/state.js';
import { describeLastRun, formatDuration, formatLastRun, toTitle } from '../utils.js';
import { say } from '../equipment.js';
import { formatTemp, getUnit, onUnitChange } from '../units.js';
import { getSavedAddress } from '../address.js';
import { findStep } from '../chart/plan.js';
import { updateJump } from '../chart/jump.js';

export function icon(name: string): string {
  return `<svg class="icon" aria-hidden="true"><use href="#icon-${name}"/></svg>`;
}

export function updateUI() {
  const s = state;
  showReadings(s);
  showStatus(statusIcon(s), formatModeStatus(s));
  setText('dashCurrent', `${(s.element_current || 0).toFixed(1)} A`);
  showInTab(`${formatTemp(s.kiln_temp, 0)} ${formatModeStatus(s).toUpperCase()}`);

  document.body.classList.remove('offline');
  setHidden('connectionBanner', true);
  updateFaultBanner(s);
  setHidden('driftBanner', !s.drift_percent);
  setText('driftPercent', `${Math.abs(s.drift_percent)}%`);
  updateControls(s);
}

function showReadings(s: FurnaceState) {
  const target = s.set_temp > 0 ? formatTemp(s.set_temp) : '--';
  setText('statusKiln', formatTemp(s.kiln_temp));
  setText('statusTarget', target);
  setHidden('statusTargetGroup', target === '--');
  updateCards(s);
  updateProgress(s);
}

export function showUnit() {
  const unit = getUnit();
  for (const name of ['C', 'F']) document.getElementById(`unit${name}`)?.setAttribute('aria-pressed', String(name === unit));
  document.querySelectorAll('.display-unit').forEach(el => { el.textContent = `°${unit}`; });
  // Before the first reading there's nothing to convert
  if (state.kiln_temp === undefined) return;
  showReadings(state);
  updateControls(state);
}

onUnitChange(showUnit);

function updateCards(s: FurnaceState) {
  const isManual = s.mode === 3;
  const canMeasure = s.voltage_known && s.current_calibrated;
  const percent = `${s.heat_percent || 0}%`;
  setText('dashHeat', canMeasure && s.heat_percent > 0 ? `${percent}, ${s.power_kw.toFixed(1)} kW` : percent);
  setText('dashCase', formatTemp(s.case_temp));

  setHidden('cardPlace', isManual);
  setHidden('cardRunTime', isManual);
  setHidden('cardLastRun', isManual);
  setHidden('cardHeld', !isManual);

  const hasRun = s.run_time_s > 0;
  setText('dashRunTime', hasRun ? formatDuration(s.run_time_s) : '--');
  setText('dashRunWaiting', s.run_waiting_s >= 60 ? `${formatDuration(s.run_waiting_s)} of it catching up` : '');
  setText('dashHeld', s.hold_time_s > 0 ? formatDuration(s.hold_time_s) : '--');

  const last = s.profile_name ? s.last_run : null;
  setText('dashLastRun', last ? formatLastRun(last) : s.profile_name ? 'Not run yet' : '--');
  setText('dashLastRunNote', last && s.profile_name ? [toTitle(s.profile_name), describeLastRun(last, new Date(s.curr_time).getTime())].filter(Boolean).join(', ') : '');

  const hasStarted = isManual ? s.hold_time_s > 0 : hasRun;
  setText('dashEnergyTitle', !hasStarted ? 'Energy' : isManual ? 'Energy, This Hold' : 'Energy, This Profile');
  const isLearning = canMeasure && s.learning_current;
  setText('dashEnergy', isLearning ? 'Calibrating...' : canMeasure ? `${s.energy_kwh.toFixed(s.energy_kwh < 1 ? 2 : 1)} kWh` : '--');
  setHidden('dashEnergyHelp', canMeasure);
  setHidden('dashEnergyLearning', !isLearning);
  setText('dashEnergyMissing', s.voltage_known ? 'Calibrate the current sensor to track energy.' : 'Enter your line voltage to track energy.');
  const since = s.start_ms ? formatTime(new Date(s.start_ms).toISOString()) : '';
  let note = `Counts from when you press ${isManual ? 'Hold Temperature' : 'Start'}`;
  if (hasStarted && isManual) note = since && `Since ${since}, when Hold Temperature was pressed`;
  else if (hasStarted) note = [toTitle(s.profile_name || ''), since && `since ${since}`].filter(Boolean).join(', ');
  setText('dashEnergyNote', canMeasure && !isLearning ? note : '');
}

function describeAgeing(s: FurnaceState): string {
  const percent = Math.round(s.ageing_percent);
  if (!s.current_calibrated || !percent) return '';
  return `The element current is ${Math.abs(percent)}% ${percent < 0 ? 'lower' : 'higher'} than when calibrated.`;
}

function showStatus(iconName: string, text: string) {
  const badge = document.getElementById('statusBadge');
  const label = document.getElementById('statusText');
  if (!badge || !label) return;
  // Only on a change, or a screen reader would read it out twice a second
  if (badge.dataset.icon !== iconName) {
    badge.dataset.icon = iconName;
    const image = document.getElementById('statusIcon');
    if (image) image.innerHTML = icon(iconName);
  }
  if (label.textContent !== text) label.textContent = text;
}

function updateProgress(s: FurnaceState) {
  const isRunning = s.mode === 2 && s.profile_state === 2;
  const isLoaded = !!s.profile_name && s.profile_length_s > 0;
  const isStarted = isActive(s) || s.profile_state === 3 || s.place_s > 0;
  setHidden('progress', !(s.mode === 2 && isLoaded && isStarted));

  setText('dashPlace', isLoaded ? formatDuration(s.place_s) : '--');
  setText('dashPlaceTotal', isLoaded ? `of ${formatDuration(s.profile_length_s)}` : '');
  setText('dashProfile', toTitle(s.profile_name || '--'));

  const percent = isLoaded ? Math.round(s.place_s / s.profile_length_s * 100) : 0;
  const bar = document.getElementById('progressBar');
  if (bar) {
    bar.setAttribute('aria-valuenow', String(percent));
    (bar.firstElementChild as HTMLElement).style.width = `${percent}%`;
  }

  const step = isLoaded ? findStep(profileCurve, s.place_s) : null;
  setText('dashStep', step ? `${step.index + 1} of ${step.count}` : s.step || '--');
  let now = '--';
  if (step) now = step.isDwell ? 'Holding' : step.target < step.from ? 'Cooling' : 'Heating';
  if (step) now += step.isDwell ? ` ${formatTemp(step.target)}` : ` to ${formatTemp(step.target)}`;
  setText('dashNow', isRunning || !step ? now : isPaused(s) ? 'Paused' : 'Not running');
  setText('dashStepLeftTitle', step?.isDwell ? 'Left in this dwell' : 'Left in this ramp');
  setText('dashStepLeft', step ? formatDuration(step.left) : '--');
  setText('dashEndTitle', isRunning ? 'Finishes' : 'Time left');
  setText('dashEnd', isRunning ? `about ${formatTime(s.prog_end)}` : formatDuration(Math.max(0, s.profile_length_s - s.place_s) || 0));
  setText('dashEndNote', isRunning && s.waiting_for_temperature ? 'Later while it waits' : '');
}

/** So it can be seen while another tab is in front */
function showInTab(text: string) {
  if (document.title !== text) document.title = text;
}

function setText(id: string, text: string) {
  const el = document.getElementById(id);
  if (el && el.textContent !== text) el.textContent = text;
}

function setHidden(id: string, isHidden: boolean) {
  const el = document.getElementById(id);
  if (el) el.hidden = isHidden;
}

function updateFaultBanner(s: FurnaceState) {
  const isFault = isOnline && s.mode === 1;
  if (isFault) {
    setText('errorMessage', s.error_message || 'Unknown fault');
    setText('faultResume', s.profile_name ? 'Choose Profile and press Start to resume.' : 'Choose Manual to hold a temperature, or load a profile.');
  }
  setHidden('faultBanner', !isFault);
}

function clockTime(time: Date): string {
  return time.toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
}

/** Stays until dismissed, because the user may have walked away since pressing Stop */
export function showStopSent(pressedAt: Date) {
  setText('stopSentMessage', say(`The Stop you pressed at ${clockTime(pressedAt)} reached the furnace at ${clockTime(new Date())}, when the connection returned.`));
  setHidden('stopSentBanner', false);
}

export function dismissStopSent() {
  setHidden('stopSentBanner', true);
}

// The last readings stay, greyed, because they're still useful after a power cut
export function showOffline(lastReading: Date | null) {
  document.body.classList.add('offline');
  showStatus('cut', lastReading ? `Last reading ${clockTime(lastReading)}` : 'No reading');

  showInTab(manualDisconnect ? 'DISCONNECTED' : 'NO CONNECTION');
  const last = lastReading ? ` Last reading ${clockTime(lastReading)}.` : '';
  setText('connectionTitle', manualDisconnect ? 'Disconnected' : 'Connection lost');
  setText('connectionMessage', (manualDisconnect ? say('Press Connect to connect to the furnace.') : getSavedAddress() ? `Trying ${getSavedAddress()}. Click the connection indicator to change the address.` : 'Reconnecting the web interface.')
    + `${last}${stopPressedAt ? '' : say(' To stop the furnace now, press OFF at the furnace.')}`);
  setHidden('bannerConnectBtn', !manualDisconnect);
  setHidden('stopPending', !stopPressedAt);
  setText('stopPendingWhen', manualDisconnect ? 'when you press Connect' : 'as soon as it reconnects');
  setHidden('connectionBanner', false);
  updateFaultBanner(state);
  updateControls(state);
}

function formatTime(time: string | null): string {
  if (!time) return '--';
  const date = new Date(time);
  const isToday = date.toDateString() === new Date(state.curr_time).toDateString();
  return isToday ? clockTime(date) : date.toLocaleString([], { month: 'short', day: 'numeric', hour: 'numeric', minute: '2-digit' });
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
  setEnabled('learnBtn', can(Allowed.LearnCurrent) && s.current_calibrated);
  setText('calibrationStatus', s.current_calibrated ? 'Calibrated' : 'Not calibrated yet');
  setText('ageingStatus', describeAgeing(s));
  setEnabled('tempInput', can(Allowed.SetTemp));
  setEnabled('tempSetBtn', can(Allowed.SetTemp));
  for (const [id, mode, command] of [['modeOff', 0, Allowed.ModeOff], ['modeProfile', 2, Allowed.ModeProfile], ['modeManual', 3, Allowed.ModeManual]] as const) {
    setEnabled(id, can(command) && s.mode !== 1);
    document.getElementById(id)?.setAttribute('aria-pressed', String(s.mode === mode));
  }

  // Only what the current mode can use
  const canChoose = s.mode === 0 || (s.mode === 2 && !isActive(s));
  setHidden('loadControls', !canChoose);
  setHidden('startControls', !(s.mode === 2 && canChoose && !!s.profile_name));
  setHidden('manualControls', s.mode !== 3);

  let blocked = '';
  if (isOnline && s.lid_open) blocked = 'The lid is open. Close it first.';
  if (isOnline && !s.main_contactor_closed) blocked = say('The main power is off. Turn on the main contactor (K2): press ON at the furnace.');
  explain('startBtn', 'startNote', blocked);
  explain('tempSetBtn', 'tempSetNote', s.manual_state === 0 ? blocked : '');
  setHidden('mainPowerOff', !isOnline || s.main_contactor_closed);
  updateJump();

  const lid = document.getElementById('lidPanel');
  if (lid) {
    const status = !isOnline ? 'unknown' : s.lid_open ? 'open' : 'closed';
    lid.hidden = !s.lid_switch_fitted;
    if (lid.dataset.status !== status) {
      lid.dataset.status = status;
      lid.innerHTML = `${icon(status === 'open' ? 'lid-open' : 'lid-closed')}<span>Lid ${status}</span>`;
    }
  }

  document.querySelectorAll<HTMLButtonElement | HTMLInputElement>('#simulatorControls button, #simulatorControls input')
    .forEach(el => { el.disabled = !isOnline; });

  setText('controlHint', isOnline ? getHint(s) : 'Controls work again once connected. Stop is sent as soon as it reconnects.');
}

// A disabled button can't be focused or tapped, so the box around it is, to show why
function explain(buttonId: string, noteId: string, reason: string) {
  setText(noteId, reason);
  const box = document.getElementById(buttonId)?.parentElement;
  if (!box) return;
  box.classList.toggle('blocked', reason !== '');
  if (reason) box.setAttribute('tabindex', '0');
  else box.removeAttribute('tabindex');
}

// What to do next, naming the buttons in the order to press them
function getHint(s: FurnaceState): string {
  const needs = [s.lid_open ? 'close the lid' : '', s.main_contactor_closed ? '' : say('press ON at the furnace')].filter(Boolean);
  const on = needs.length ? `${needs.join(', ')}, then ` : '';
  const capital = (text: string) => text[0].toUpperCase() + text.slice(1);
  const step = s.step ? ` at step ${s.step}` : '';

  if (s.mode === 1) return 'Fix the fault shown at the top of the page, then press Clear Fault.';
  if (s.is_restored) {
    const mode = s.mode === 2 ? '' : 'choose Profile and ';
    return `Previous run interrupted${step}. ${capital(`${on}${mode}press Start to resume.`)} `
      + say(`The furnace was ${formatTemp(s.restored_kiln_temp)} and is now ${formatTemp(s.kiln_temp)}.`);
  }
  if (isPaused(s)) {
    if (!s.lid_open) return 'The lid is closed. Heating starts again in a moment.';
    const left = s.pause_left_s >= 60 ? `${Math.ceil(s.pause_left_s / 60)} min` : `${s.pause_left_s} s`;
    return `Paused because the lid is open. Heating starts again by itself when the lid closes. If it stays open, the ${s.mode === 2 ? 'run' : 'hold'} stops in ${left}.`;
  }
  if (s.lid_timed_out) {
    const next = s.mode === 2 ? 'press Start to resume' : 'enter a temperature and press Hold Temperature';
    return `Stopped because the lid was open for too long. ${capital(`${on}${next}.`)}`;
  }
  if (s.mode === 0) {
    return s.profile_name ? `${toTitle(s.profile_name)} is loaded. Choose Profile to use it.`
      : 'Load a profile, or choose Manual to hold a temperature.';
  }
  if ((s.mode === 2 && s.profile_state === 5) || (s.mode === 3 && s.manual_state === 2)) {
    return `Testing the heater contactor (K1) and SSR${s.self_test_step ? `, step ${s.self_test_step} of 4` : ''}. Heating starts if they pass.`;
  }
  if (s.mode === 3) {
    return s.manual_state === 1 ? 'Holding the temperature. Press Stop to switch the heat off.'
      : capital(`${on}enter a temperature and press Hold Temperature.`);
  }
  switch (s.profile_state) {
    case 1: return capital(`${on}press Start to run the profile.`);
    case 2: return s.waiting_for_temperature ? say('Waiting for the furnace to get close to its target. The profile continues by itself.') : '';
    case 3: return `Run stopped${step}. ${capital(`${on}press Start to resume.`)}`;
    case 4: return `Profile finished. ${capital(`${on}press Start to run it again, or load another.`)}`;
    default: return 'Choose a profile, then press Load Profile.';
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
