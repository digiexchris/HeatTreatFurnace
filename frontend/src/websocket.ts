// WebSocket connection management

import { say, setEquipment } from './equipment.js';
import { convertMessage } from './units.js';
import { forgetClock, setClock, toLocal } from './clock.js';
import { nameSimulatedFaults, showSimulatedConditions } from './commands.js';
import { relabelChart } from './chart/dashboard.js';
import {
  ws, setWs, setState, manualDisconnect, setManualDisconnect,
  reconnectTimeout, setReconnectTimeout,
  RECONNECT_INTERVAL_MS, SILENCE_TIMEOUT_MS, resetChartData,
  state,
  setIsSimulator, setTimeScale, furnaceNow, isSimulator, timeScale,
  setIsOnline, stopPressedAt, setStopPressedAt,
} from './state.js';
import type { FurnaceState, FurnaceModeCode, ProfileSubStateCode, ManualSubStateCode, IncomingMessage } from './types/state.js';
import { encodeSetClockCommand, encodeSetTimeScaleCommand, encodeStopCommand, sendRequest, RequestTimeout } from './flatbuffers.js';
import { getAddress, getSavedAddress, parseAddress, saveAddress } from './address.js';
import { getErrorMessage } from './utils.js';
import { log, refreshSystem } from './views/system.js';
import { recordRecent } from './chart/recent.js';
import { updateUI, showOffline, showCommandError, showStopSent } from './ui/statusbar.js';
import { addChartPoint, loadChartHistory, updateChartData } from './chart/dashboard.js';
import { renamePreferences } from './views/preferences.js';
import { reloadView } from './router.js';
import { loadProfileSelect } from './views/profiles.js';
import { forgetProfileCurve, handleProfileCurveUpdate } from './chart/profile.js';
import {
  decodeServerMessage,
  resolvePendingRequest,
  DecodedServerMessage,
  DecodedState,
} from './flatbuffers.js';

let silenceTimeout: number | null = null;
let lastReading: Date | null = null;

function clearTimers() {
  if (reconnectTimeout !== null) window.clearTimeout(reconnectTimeout);
  if (silenceTimeout !== null) window.clearTimeout(silenceTimeout);
  setReconnectTimeout(null);
  silenceTimeout = null;
}

// Forget the socket instead of waiting for it to close, which can take minutes if the furnace has lost power
function dropConnection(socket: WebSocket, reason: string) {
  if (ws !== socket) return;
  setWs(null);
  clearTimers();
  socket.close();
  setConnected(false);
  log('error', `${reason} - reconnecting in ${RECONNECT_INTERVAL_MS / 1000}s...`);
  setReconnectTimeout(window.setTimeout(connect, RECONNECT_INTERVAL_MS));
}

function restartSilenceTimer(socket: WebSocket) {
  if (silenceTimeout !== null) window.clearTimeout(silenceTimeout);
  silenceTimeout = window.setTimeout(() => dropConnection(socket, 'No answer'), SILENCE_TIMEOUT_MS);
}

export function connect() {
  if (manualDisconnect) return;

  const wsUrl = `ws://${getAddress()}/ws`;
  log('sent', `Connecting to ${wsUrl}...`);

  clearTimers();
  const socket = new WebSocket(wsUrl);
  socket.binaryType = 'arraybuffer';
  setWs(socket);
  restartSilenceTimer(socket);

  socket.onopen = () => {
    if (ws !== socket) return;
    restartSilenceTimer(socket);
    setConnected(true);
    log('ack', 'Connected (FlatBuffers mode)');
    if (stopPressedAt) void deliverStop(true);
    // It may have restarted, and it can't know the time by itself without the internet
    forgetClock();
    socket.send(encodeSetClockCommand(Date.now()));
    void loadProfileSelect();
    resetChartData();
    void loadChartHistory();
    forgetProfileCurve();
    reloadView();
  };

  socket.onclose = () => dropConnection(socket, 'Disconnected');
  socket.onerror = () => log('error', 'WebSocket error');

  socket.onmessage = (e: MessageEvent) => {
    if (ws !== socket) return;
    restartSilenceTimer(socket);
    try {
      if (e.data instanceof ArrayBuffer) {
        const msg = decodeServerMessage(e.data);
        if (msg) {
          handleFlatBuffersMessage(msg);
        }
      } else {
        const msg = JSON.parse(e.data as string);
        handleMessage(msg);
      }
    } catch (err) {
      log('error', `Parse error: ${getErrorMessage(err)}`);
    }
  };
}

// Kept until the furnace confirms it. A dead connection can look alive for 10 seconds, so having sent it isn't enough
export function sendStop() {
  setStopPressedAt(new Date());
  if (manualDisconnect) manualConnect();
  else if (ws && ws.readyState === WebSocket.OPEN) void deliverStop(false);
  else setConnected(false);
}

export function cancelStop() {
  setStopPressedAt(null);
  setConnected(false);
}

const STOP_RETRY_MS = 2000;

async function deliverStop(isLate: boolean) {
  const socket = ws;
  const pressedAt = stopPressedAt;
  if (!socket) return;
  showCommandError(null);
  // Repeating Stop is harmless, so keep trying until it's answered, cancelled, or the connection changes
  while (pressedAt && ws === socket && stopPressedAt === pressedAt) {
    log('sent', '[FlatBuffers] stop');
    try {
      await sendRequest(socket, encodeStopCommand(), STOP_RETRY_MS);
      showCommandError(null);
      if (isLate) showStopSent(pressedAt);
      setStopPressedAt(null);
    } catch (err) {
      if (ws !== socket) return;
      if (err instanceof RequestTimeout) {
        showCommandError(say("The furnace hasn't confirmed Stop yet. Trying again. To stop now, press OFF at the furnace."));
      } else {
        showCommandError(`Stop failed: ${getErrorMessage(err)} ${say('Press Stop again, or press OFF at the furnace.')}`);
        setStopPressedAt(null);
      }
    }
  }
}

export function disconnect() {
  setManualDisconnect(true);
  clearTimers();
  const socket = ws;
  setWs(null);
  socket?.close();
  setConnected(false);
}

export function manualConnect() {
  setManualDisconnect(false);
  setConnected(false);
  connect();
}

export function showAddress() {
  const input = document.getElementById('furnaceAddress') as HTMLInputElement | null;
  if (input) input.value = getAddress();
  const message = document.getElementById('addressMessage');
  if (message) message.textContent = '';
  const reset = document.getElementById('addressResetBtn');
  if (reset) reset.hidden = getSavedAddress() === '';
}

/** An empty address goes back to the furnace that this page came from */
export function changeAddress(isReset = false) {
  const input = document.getElementById('furnaceAddress') as HTMLInputElement | null;
  const message = document.getElementById('addressMessage');
  if (!input || !message) return;
  const address = isReset ? window.location.host : parseAddress(input.value);
  if (address === null) {
    message.textContent = 'Enter a name or IP address, such as 192.168.1.50.';
    return;
  }
  if (stopPressedAt) {
    // It would reach the wrong furnace
    message.textContent = say("A Stop is waiting to be sent to this furnace. Wait for it, or press Cancel Stop, before changing the address.");
    return;
  }
  if (address !== getAddress()) {
    // Nothing from the previous furnace may look like this one's
    lastReading = null;
    setState({} as FurnaceState);
    resetChartData();
    updateChartData();
    updateUI();
  }
  saveAddress(address);
  disconnect();
  manualConnect();
  showAddress();
}

function setConnected(connected: boolean) {
  const el = document.getElementById('connection');
  if (!el) return;
  el.classList.toggle('connected', connected);

  const span = el.querySelector('span');
  if (span) span.textContent = connected ? 'Connected' : manualDisconnect ? 'Disconnected' : 'Reconnecting...';

  const connectBtn = document.getElementById('connectBtn') as HTMLButtonElement | null;
  const disconnectBtn = document.getElementById('disconnectBtn') as HTMLButtonElement | null;
  if (connectBtn) connectBtn.disabled = !manualDisconnect;
  if (disconnectBtn) disconnectBtn.disabled = manualDisconnect;

  if (!connected) {
    setIsOnline(false);
    showOffline(lastReading);
  }
}

// Only a reading counts as being online: an open socket alone would make the old ones look live
function showReading(s: FurnaceState) {
  setState(s);
  setIsOnline(true);
  lastReading = new Date();
  updateUI();
}

function handleMessage(msg: IncomingMessage) {
  if (msg.type !== 'state') {
    log(msg.type, JSON.stringify('data' in msg ? msg.data : msg));
  }

  if (msg.type === 'state') {
    showReading(msg.data as FurnaceState);
    handleProfileCurveUpdate();
    addChartPoint(state);
  }
}

function updateSimulatorUI() {
  const container = document.getElementById('simulatorControls');
  const slider = document.getElementById('timeScaleSlider') as HTMLInputElement | null;
  const label = document.getElementById('timeScaleLabel');
  const badge = document.getElementById('simulatorBadge');
  
  if (container) {
    container.style.display = isSimulator ? 'flex' : 'none';
  }
  if (slider && Math.abs(slider.valueAsNumber - timeScale) > 0.1) {
    slider.value = String(timeScale);
  }
  if (label) {
    label.textContent = `${timeScale.toFixed(1)}x`;
  }
  const lid = document.getElementById('simulatedLid') as HTMLInputElement | null;
  if (lid) lid.checked = state.lid_open;
  const internet = document.getElementById('simulatedInternet') as HTMLInputElement | null;
  if (internet) internet.checked = state.simulated_internet;
  document.querySelectorAll<HTMLInputElement>('#simulatedFaults input').forEach((box, i) => {
    box.checked = ((state.simulated_faults >> i) & 1) !== 0;
  });
  showSimulatedConditions(state.simulated_conditions);
  if (badge) {
    badge.style.display = isSimulator ? 'inline' : 'none';
  }
}

export function sendTimeScale(scale: number) {
  if (ws && ws.readyState === WebSocket.OPEN) {
    ws.send(encodeSetTimeScaleCommand(scale));
  }
}

function handleFlatBuffersMessage(msg: DecodedServerMessage) {
  if ('requestId' in msg && msg.requestId > 0) {
    if (resolvePendingRequest(msg.requestId, msg)) {
      return;
    }
  }

  switch (msg.type) {
    case 'state': {
      const s = msg as DecodedState;
      // Before everything that uses the time
      setClock(s.clockMs, s.currTimeMs);
      const toIso = (ms: number) => ms ? new Date(toLocal(ms)).toISOString() : null;
      const newState: FurnaceState = {
        mode: s.mode as FurnaceModeCode,
        profile_state: s.profileState as ProfileSubStateCode,
        manual_state: s.manualState as ManualSubStateCode,
        profile_name: s.profileName,
        kiln_temp: s.kilnTemp,
        set_temp: s.setTemp,
        board_temp: s.boardTemp,
        case_temp: s.caseTemp,
        heat_percent: s.heatPercent,
        temp_change: s.tempChange,
        step: s.step || '',
        prog_start: toIso(Number(s.progStartMs)),
        prog_end: toIso(Number(s.progEndMs)),
        curr_time: new Date(furnaceNow ?? Date.now()).toISOString(),
        time_source: s.timeSource,
        simulated_internet: s.simulatedInternet,
        error_message: s.errorMessage,
        allowed_commands: s.allowedCommands,
        waiting_for_temperature: s.waitingForTemperature,
        heater_contactor_closed: s.heaterContactorClosed,
        main_contactor_closed: s.mainContactorClosed,
        element_current: s.elementCurrent,
        current_calibrated: s.currentCalibrated,
        learning_current: s.learningCurrent,
        ageing_percent: s.ageingPercent,
        drift_percent: s.driftPercent,
        simulated_faults: s.simulatedFaults,
        simulated_conditions: s.simulatedConditions,
        self_test_step: s.selfTestStep,
        energy_kwh: s.energyKwh,
        is_restored: s.isRestored,
        restored_kiln_temp: s.restoredKilnTemp,
        place_s: s.placeS,
        stopped_place_s: s.stoppedPlaceS,
        start_ms: toLocal(s.startMs),
        run_time_s: s.runTimeS,
        run_waiting_s: s.runWaitingS,
        hold_time_s: s.holdTimeS,
        run_ended: s.runEnded,
        voltage_known: s.voltageKnown,
        power_kw: s.powerKw,
        last_run: s.lastRun && { ...s.lastRun, endMs: toLocal(s.lastRun.endMs) },
        profile_length_s: s.profileLengthS,
        place_segment: s.placeSegment,
        lid_open: s.lidOpen,
        pause_left_s: s.pauseLeftS,
        lid_timed_out: s.lidTimedOut,
        lid_switch_fitted: s.lidSwitchFitted,
        fault_code: s.faultCode,
        last_fault_code: s.lastFaultCode,
        equipment: s.equipment,
        ssr_report_number: s.ssrReportNumber,
        ssr_report_ms: s.ssrReportMs,
        ssr_on_ms: s.ssrOnMs,
        ssr_on_current: s.ssrOnCurrent,
      };
      setIsSimulator(s.isSimulator);
      setTimeScale(s.timeScale);
      if (setEquipment(s.equipment)) {
        nameSimulatedFaults();
        relabelChart();
        renamePreferences();
      }
      showReading(newState);
      updateSimulatorUI();
      handleProfileCurveUpdate();
      addChartPoint(newState);
      recordRecent(newState);
      refreshSystem();
      break;
    }
    case 'ack':
      log('ack', `success: ${msg.success}${msg.error ? `, error: ${msg.error}` : ''}`);
      if (!msg.success) showCommandError(convertMessage(msg.error || say('The furnace refused the command.')));
      break;
    case 'error':
      log('error', `Error ${msg.code}: ${msg.message}`);
      break;
    default:
      log('received', `Unknown message type: ${msg.type}`);
  }
}

