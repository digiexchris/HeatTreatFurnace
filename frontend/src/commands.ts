// Command sending functions

import { ask } from './ui/ask.js';
import { ws } from './state.js';
import { log } from './views/system.js';
import { showCommandError } from './ui/statusbar.js';
import { sendStop } from './websocket.js';
import { say } from './equipment.js';
import { convertText, getUnit, onUnitChange } from './units.js';
import { fromCelsius, toCelsius } from './profile.js';
import { NOT_CONNECTED } from './utils.js';
import { SIMULATED_CONDITIONS, SIMULATED_FAULTS } from './types/state.js';
import {
  encodeStartCommand,
  encodeJumpCommand,
  encodeLoadCommand,
  encodeUnloadCommand,
  encodeSetTempCommand,
  encodeSetModeCommand,
  encodeClearFaultCommand,
  encodePressButtonCommand,
  encodeCalibrateCurrentCommand,
  encodeLearnCurrentCommand,
  encodeDismissDriftCommand,
  encodeSetSimulatedConditionCommand,
  encodeSetSimulatedFaultCommand,
  encodeSetLidCommand,
  encodeSetInternetCommand,
} from './flatbuffers.js';

export function sendCommand(action: string, params: Record<string, unknown> = {}) {
  if (action === 'stop') {
    sendStop();
    return;
  }
  if (!ws || ws.readyState !== WebSocket.OPEN) {
    log('error', 'Not connected');
    showCommandError(say(NOT_CONNECTED));
    return;
  }
  
  let encoded: Uint8Array | null = null;
  
  switch (action) {
    case 'start':
      encoded = encodeStartCommand();
      break;
    case 'jump':
      encoded = encodeJumpCommand(params.seconds as number);
      break;
    case 'load':
      encoded = encodeLoadCommand(params.profile as string);
      break;
    case 'unload':
      encoded = encodeUnloadCommand();
      break;
    case 'set_temp':
      encoded = encodeSetTempCommand(params.temperature as number);
      break;
    case 'set_mode':
      encoded = encodeSetModeCommand(params.mode as number);
      break;
    case 'clear_fault':
      encoded = encodeClearFaultCommand();
      break;
    case 'press_button':
      encoded = encodePressButtonCommand(params.on === true);
      break;
    case 'set_lid':
      encoded = encodeSetLidCommand(params.open === true);
      break;
    case 'set_internet':
      encoded = encodeSetInternetCommand(params.connected === true);
      break;
    case 'calibrate_current':
      encoded = encodeCalibrateCurrentCommand(params.current as number);
      break;
    case 'learn_current':
      encoded = encodeLearnCurrentCommand();
      break;
    case 'dismiss_drift':
      encoded = encodeDismissDriftCommand();
      break;
    case 'set_simulated_fault':
      encoded = encodeSetSimulatedFaultCommand(params.fault as number, params.active === true);
      break;
    case 'set_simulated_condition':
      encoded = encodeSetSimulatedConditionCommand(params.condition as number, params.value as number);
      break;
    default:
      log('error', `Unknown command: ${action}`);
      return;
  }
  
  if (encoded) {
    showCommandError(null);
    log('sent', `[FlatBuffers] ${action}`);
    ws.send(encoded);
  }
}

export function loadProfile() {
  const select = document.getElementById('profileSelect') as HTMLSelectElement | null;
  if (!select) {
    log('error', 'Profile select not found');
    return;
  }
  const profile = select.value;
  if (!profile) {
    showCommandError('Choose a profile first.');
    return;
  }
  sendCommand('load', { profile });
}

export function clearProfile() {
  sendCommand('unload');
  const select = document.getElementById('profileSelect') as HTMLSelectElement | null;
  if (select) select.value = '';
}

export function setTemperature() {
  const input = document.getElementById('tempInput') as HTMLInputElement | null;
  const temp = input ? parseFloat(input.value) : NaN;
  if (Number.isNaN(temp)) {
    showCommandError('Enter a temperature first.');
    return;
  }
  sendCommand('set_temp', { temperature: toCelsius(temp, getUnit()) });
}

onUnitChange(before => {
  const input = document.getElementById('tempInput') as HTMLInputElement | null;
  if (input) input.value = convertText(input.value, before);
});

export function calibrateCurrent() {
  const input = document.getElementById('clampCurrent') as HTMLInputElement | null;
  const current = input ? parseFloat(input.value) : NaN;
  if (Number.isNaN(current)) {
    showCommandError('Enter the clamp meter reading in amps first.');
    return;
  }
  sendCommand('calibrate_current', { current });
}

export async function learnCurrent() {
  const message = say('Do this after fitting new elements. The furnace forgets the current of the old elements, and measures the new ones by itself as it heats, at each temperature. You do not need a clamp meter. If you also changed the current sensor or its wiring, use Calibrate instead, with a clamp meter.');
  if (await ask('Calibrate the element current again?', message, 'Calibrate Element Current')) sendCommand('learn_current');
}

export function initSimulatedFaults() {
  const container = document.getElementById('simulatedFaults');
  if (!container) return;
  SIMULATED_FAULTS.forEach((name, fault) => {
    const label = document.createElement('label');
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.addEventListener('change', () => sendCommand('set_simulated_fault', { fault, active: box.checked }));
    const text = document.createElement('span');
    text.dataset.text = name;
    text.textContent = ` ${say(name)}`;
    label.append(box, text);
    container.appendChild(label);
  });
}

export function initSimulatedConditions() {
  const container = document.getElementById('simulatedConditions');
  if (!container) return;
  SIMULATED_CONDITIONS.forEach(({ name, unit }, condition) => {
    const label = document.createElement('label');
    const input = document.createElement('input');
    input.type = 'number';
    input.step = 'any';
    input.addEventListener('change', () => {
      const value = input.valueAsNumber;
      if (Number.isFinite(value)) sendCommand('set_simulated_condition', { condition, value: unit === 'temperature' ? toCelsius(value, getUnit()) : value });
    });
    const text = document.createElement('span');
    text.textContent = name;
    const shownUnit = document.createElement('span');
    shownUnit.className = 'condition-unit';
    shownUnit.textContent = unit;
    label.append(text, input, shownUnit);
    container.appendChild(label);
  });
}

export function showSimulatedConditions(values: number[]) {
  document.querySelectorAll<HTMLElement>('#simulatedConditions label').forEach((label, i) => {
    const input = label.querySelector('input');
    if (!input || values[i] === undefined) return;
    const isTemp = SIMULATED_CONDITIONS[i].unit === 'temperature';
    const value = isTemp ? fromCelsius(values[i], getUnit()) : values[i];
    if (input !== document.activeElement) input.value = String(Math.round(value * 10) / 10);
    const unit = label.querySelector('.condition-unit');
    if (unit && isTemp) unit.textContent = `°${getUnit()}`;
  });
}

/** After the equipment's name changes */
export function nameSimulatedFaults() {
  document.querySelectorAll<HTMLElement>('#simulatedFaults [data-text]').forEach(text => { text.textContent = ` ${say(text.dataset.text ?? '')}`; });
}

export function setMode(mode: number) {
  sendCommand('set_mode', { mode });
}
