// Command sending functions

import { ws } from './state.js';
import { log } from './views/system.js';
import { showCommandError } from './ui/statusbar.js';
import { sendStop } from './websocket.js';
import { SIMULATED_FAULTS } from './types/state.js';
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
  encodeSetSimulatedFaultCommand,
  encodeSetLidCommand,
} from './flatbuffers.js';

export function sendCommand(action: string, params: Record<string, unknown> = {}) {
  if (action === 'stop') {
    sendStop();
    return;
  }
  if (!ws || ws.readyState !== WebSocket.OPEN) {
    log('error', 'Not connected');
    showCommandError('Not connected to the furnace. Wait for it to reconnect, or press Connect.');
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
  sendCommand('set_temp', { temperature: temp });
}

export function calibrateCurrent() {
  const input = document.getElementById('clampCurrent') as HTMLInputElement | null;
  const current = input ? parseFloat(input.value) : NaN;
  if (Number.isNaN(current)) {
    showCommandError('Enter the clamp meter reading in amps first.');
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

export function setMode(mode: number) {
  sendCommand('set_mode', { mode });
}
