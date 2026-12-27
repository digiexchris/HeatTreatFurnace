// Status bar and UI updates

import { state, isLoadAllowed, setIsLoadAllowed } from '../state.js';
import { Allowed, formatModeStatus, statusClass } from '../types/state.js';
import type { FurnaceState } from '../types/state.js';
import { formatTemp } from '../utils.js';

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
    badge.className = 'program-status ' + statusClass(s);
  }

  // Dashboard
  const dashKiln = document.getElementById('dashKiln');
  const dashTarget = document.getElementById('dashTarget');
  const dashEnv = document.getElementById('dashEnv');
  const dashCase = document.getElementById('dashCase');
  const dashStatus = document.getElementById('dashStatus');
  const dashProgram = document.getElementById('dashProgram');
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
  if (dashProgram) dashProgram.textContent = s.program_name || '--';
  if (dashStep) dashStep.textContent = s.step || '--';
  if (dashHeat) dashHeat.textContent = `${s.heat_percent || 0}%`;
  if (dashCurrent) dashCurrent.textContent = `${(s.element_current || 0).toFixed(1)} A`;
  const dashEnergy = document.getElementById('dashEnergy');
  if (dashEnergy) dashEnergy.textContent = `${(s.energy_kwh || 0).toFixed(2)} kWh`;
  if (dashStart) dashStart.textContent = formatTime(s.prog_start);
  if (dashEnd) dashEnd.textContent = formatTime(s.prog_end);
  if (dashTime) dashTime.textContent = formatTime(s.curr_time);
  if (dashChange) dashChange.textContent = `${(s.temp_change || 0).toFixed(1)}°C/h`;

  updateControls(s);
  updateModeSelector(s.mode);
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
  const can = (command: number) => (s.allowed_commands & command) !== 0;

  setIsLoadAllowed(can(Allowed.Load));
  applyProgramLoadButtons();
  setEnabled('programSelect', can(Allowed.Load));
  setEnabled('sidebarLoadBtn', can(Allowed.Load));
  setEnabled('sidebarClearBtn', can(Allowed.Unload));
  setEnabled('startBtn', can(Allowed.Start));
  setEnabled('stopBtn', can(Allowed.Stop));
  setEnabled('clampCurrent', can(Allowed.CalibrateCurrent));
  setEnabled('calibrateBtn', can(Allowed.CalibrateCurrent));
  const calibration = document.getElementById('calibrationStatus');
  if (calibration) calibration.textContent = s.current_calibrated ? '' : '(uncalibrated)';
  setEnabled('tempInput', can(Allowed.SetTemp));
  setEnabled('tempSetBtn', can(Allowed.SetTemp));
  setEnabled('modeSelect', can(Allowed.ModeOff | Allowed.ModeProfile | Allowed.ModeManual));
  setEnabled('modeSetBtn', can(Allowed.ModeOff | Allowed.ModeProfile | Allowed.ModeManual));

  const hint = document.getElementById('controlHint');
  if (hint) hint.textContent = getHint(s);
}

function getHint(s: FurnaceState): string {
  if (s.mode === 1) return `Fault ${s.error_message || ''}`;
  if (s.is_restored) {
    return `A run was interrupted by a restart at ${s.step || 'an unknown step'}. The kiln was ${formatTemp(s.restored_kiln_temp)} then, and is ${formatTemp(s.kiln_temp)} now. `
      + `To resume it, ${s.main_contactor_closed ? '' : 'press ON at the furnace, then '}${s.mode === 2 ? 'click Start' : 'choose Profile mode'}`;
  }
  if (!s.main_contactor_closed) return 'Main contactor is open: press ON at the furnace before heating';
  if ((s.mode === 2 && s.profile_state === 5) || (s.mode === 3 && s.manual_state === 2)) {
    return `Testing the contactor and SSR before heating${s.self_test_step ? `: step ${s.self_test_step} of 4` : ''}`;
  }
  if (s.waiting_for_temperature) return 'Profile clock paused until the kiln is near its target';
  return '';
}

let errorTimeout: number | null = null;

export function showCommandError(message: string | null) {
  const el = document.getElementById('commandError');
  if (!el) return;
  el.textContent = message || '';
  if (errorTimeout !== null) window.clearTimeout(errorTimeout);
  errorTimeout = message ? window.setTimeout(() => { el.textContent = ''; }, 10000) : null;
}

export function applyProgramLoadButtons() {
  document.querySelectorAll<HTMLButtonElement>('.program-load-btn').forEach(btn => {
    btn.disabled = !isLoadAllowed;
    btn.classList.toggle('primary', isLoadAllowed);
    btn.classList.toggle('running-disabled', !isLoadAllowed);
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
