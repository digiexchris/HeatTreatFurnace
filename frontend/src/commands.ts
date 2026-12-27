// Command sending functions

import { ws } from './state.js';
import { log } from './views/debug.js';
import { getErrorMessage } from './utils.js';
import { showCommandError } from './ui/statusbar.js';
import { SIMULATED_FAULTS } from './types/state.js';
import {
  encodeStartCommand,
  encodeStopCommand,
  encodeLoadCommand,
  encodeUnloadCommand,
  encodeSetTempCommand,
  encodeSetModeCommand,
  encodeClearFaultCommand,
  encodePressButtonCommand,
  encodeCalibrateCurrentCommand,
  encodeSetSimulatedFaultCommand,
} from './flatbuffers.js';

export function sendCommand(action: string, params: Record<string, unknown> = {}) {
  if (!ws || ws.readyState !== WebSocket.OPEN) {
    log('error', 'Not connected');
    showCommandError('Not connected');
    return;
  }
  
  let encoded: Uint8Array | null = null;
  
  switch (action) {
    case 'start':
      encoded = encodeStartCommand(
        params.segment as number | undefined,
        params.minute as number | undefined
      );
      break;
    case 'stop':
      encoded = encodeStopCommand();
      break;
    case 'load':
      encoded = encodeLoadCommand(params.program as string);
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
    case 'calibrate_current':
      encoded = encodeCalibrateCurrentCommand(params.current as number);
      break;
    case 'set_simulated_fault':
      encoded = encodeSetSimulatedFaultCommand(params.fault as number, params.active === true);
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

export function loadProgram() {
  const select = document.getElementById('programSelect') as HTMLSelectElement | null;
  if (!select) {
    log('error', 'Program select not found');
    return;
  }
  const program = select.value;
  if (!program) {
    log('error', 'Select a program first');
    return;
  }
  sendCommand('load', { program });
}

export function clearProgram() {
  sendCommand('unload');
  const select = document.getElementById('programSelect') as HTMLSelectElement | null;
  if (select) select.value = '';
}

export function setTemperature() {
  const input = document.getElementById('tempInput') as HTMLInputElement | null;
  const temp = input ? parseFloat(input.value) : NaN;
  if (Number.isNaN(temp)) {
    log('error', 'Invalid temperature');
    return;
  }
  sendCommand('set_temp', { temperature: temp });
}

export function calibrateCurrent() {
  const input = document.getElementById('clampCurrent') as HTMLInputElement | null;
  const current = input ? parseFloat(input.value) : NaN;
  if (Number.isNaN(current)) {
    showCommandError('Enter the clamp meter reading in amps');
    return;
  }
  sendCommand('calibrate_current', { current });
}

export function initSimulatedFaults() {
  const container = document.getElementById('simulatedFaults');
  if (!container) return;
  SIMULATED_FAULTS.forEach((name, fault) => {
    const label = document.createElement('label');
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.addEventListener('change', () => sendCommand('set_simulated_fault', { fault, active: box.checked }));
    label.append(box, ` ${name}`);
    container.appendChild(label);
  });
}

export function setMode() {
  const select = document.getElementById('modeSelect') as HTMLSelectElement | null;
  if (!select) {
    log('error', 'Mode select not found');
    return;
  }
  const value = select.value;
  const modeMap: Record<string, number> = { off: 0, profile: 2, manual: 3 };
  const mode = modeMap[value];
  if (mode === undefined) {
    log('error', `Unknown mode: ${value}`);
    return;
  }
  sendCommand('set_mode', { mode });
}

export async function reboot() {
  if (!window.confirm('Reboot the device?')) return;
  log('sent', 'POST /api/reboot');
  try {
    const res = await window.fetch('/api/reboot', { method: 'POST' });
    const data = await res.json();
    log('ack', JSON.stringify(data));
  } catch (err) {
    log('error', getErrorMessage(err));
  }
}

