/**
 * FlatBuffers encode/decode helpers for Furnace WebSocket protocol
 */

import { say } from './equipment.js';
import * as flatbuffers from 'flatbuffers';

// Import generated types
import { ClientEnvelope } from './generated/furnace/client-envelope.js';
import { ServerEnvelope } from './generated/furnace/server-envelope.js';
import { ClientMessage } from './generated/furnace/client-message.js';
import { ServerMessage } from './generated/furnace/server-message.js';
import { BackupResponse } from './generated/furnace/backup-response.js';
import { GetBackupRequest } from './generated/furnace/get-backup-request.js';
import { RestoreBackupRequest } from './generated/furnace/restore-backup-request.js';

// Commands
import { StartCommand } from './generated/furnace/start-command.js';
import { StopCommand } from './generated/furnace/stop-command.js';
import { JumpCommand } from './generated/furnace/jump-command.js';
import { LoadCommand } from './generated/furnace/load-command.js';
import { UnloadCommand } from './generated/furnace/unload-command.js';
import { SetTempCommand } from './generated/furnace/set-temp-command.js';
import { SetTimeScaleCommand } from './generated/furnace/set-time-scale-command.js';
import { SetModeCommand } from './generated/furnace/set-mode-command.js';
import { ClearFaultCommand } from './generated/furnace/clear-fault-command.js';
import { PressButtonCommand } from './generated/furnace/press-button-command.js';
import { FurnaceButton } from './generated/furnace/furnace-button.js';
import { CalibrateCurrentCommand } from './generated/furnace/calibrate-current-command.js';
import { LearnCurrentCommand } from './generated/furnace/learn-current-command.js';
import { DismissDriftCommand } from './generated/furnace/dismiss-drift-command.js';
import { SetLidCommand } from './generated/furnace/set-lid-command.js';
import { SetClockCommand } from './generated/furnace/set-clock-command.js';
import { SetInternetCommand } from './generated/furnace/set-internet-command.js';
import type { Startup as FbStartup } from './generated/furnace/startup.js';
import type { Startup } from './clock.js';
import { SetSimulatedFaultCommand } from './generated/furnace/set-simulated-fault-command.js';
import { SetSimulatedConditionCommand } from './generated/furnace/set-simulated-condition-command.js';

// Requests
import { HistoryRequest } from './generated/furnace/history-request.js';
import { ListProfilesRequest } from './generated/furnace/list-profiles-request.js';
import { GetProfileRequest } from './generated/furnace/get-profile-request.js';
import { SaveProfileRequest } from './generated/furnace/save-profile-request.js';
import { DeleteProfileRequest } from './generated/furnace/delete-profile-request.js';
import { GetPreferencesRequest } from './generated/furnace/get-preferences-request.js';
import { SavePreferencesRequest } from './generated/furnace/save-preferences-request.js';
import { GetDebugInfoRequest } from './generated/furnace/get-debug-info-request.js';
import { ListLogsRequest } from './generated/furnace/list-logs-request.js';
import { GetLogRequest } from './generated/furnace/get-log-request.js';

// Responses
import { State } from './generated/furnace/state.js';
import { Ack } from './generated/furnace/ack.js';
import { HistoryResponse } from './generated/furnace/history-response.js';
import { LastRun } from './generated/furnace/last-run.js';
import type { LastRunInfo } from './types/state.js';
import { ProfileListResponse } from './generated/furnace/profile-list-response.js';
import { ProfileContentResponse } from './generated/furnace/profile-content-response.js';
import { PreferencesResponse } from './generated/furnace/preferences-response.js';
import { DebugInfoResponse } from './generated/furnace/debug-info-response.js';
import { LogListResponse } from './generated/furnace/log-list-response.js';
import { LogContentResponse } from './generated/furnace/log-content-response.js';
import { Error as FbError } from './generated/furnace/error.js';

import { FurnaceMode } from './generated/furnace/furnace-mode.js';
import { ProfileSubState } from './generated/furnace/profile-sub-state.js';
import { ManualSubState } from './generated/furnace/manual-sub-state.js';
import { MarkerType } from './generated/furnace/marker-type.js';

// Re-export enums for external use
export { ClientMessage, ServerMessage, FurnaceMode, ProfileSubState, ManualSubState, MarkerType };

// =============================================================================
// Request ID Management
// =============================================================================

let nextRequestId = 1;

export function getNextRequestId(): number {
  return nextRequestId++;
}

// Pending request callbacks
type ResponseCallback = (response: DecodedServerMessage) => void;
const pendingRequests = new Map<number, ResponseCallback>();

export function registerPendingRequest(requestId: number, callback: ResponseCallback): void {
  pendingRequests.set(requestId, callback);
}

export function resolvePendingRequest(requestId: number, response: DecodedServerMessage): boolean {
  const callback = pendingRequests.get(requestId);
  if (callback) {
    pendingRequests.delete(requestId);
    callback(response);
    return true;
  }
  return false;
}

// =============================================================================
// Decoded Message Types (for application use)
// =============================================================================

export interface DecodedState {
  type: 'state';
  mode: number;
  profileState: number;
  manualState: number;
  profileName: string | null;
  kilnTemp: number;
  setTemp: number;
  boardTemp: number;
  caseTemp: number;
  heatPercent: number;
  tempChange: number;
  step: string | null;
  progStartMs: bigint;
  progEndMs: bigint;
  currTimeMs: number;
  clockMs: number;
  timeSource: number;
  simulatedInternet: boolean;
  errorMessage: string | null;
  allowedCommands: number;
  waitingForTemperature: boolean;
  heaterContactorClosed: boolean;
  mainContactorClosed: boolean;
  elementCurrent: number;
  currentCalibrated: boolean;
  learningCurrent: boolean;
  ageingPercent: number;
  driftPercent: number;
  simulatedFaults: number;
  simulatedConditions: number[];
  selfTestStep: number;
  energyKwh: number;
  isRestored: boolean;
  restoredKilnTemp: number;
  placeS: number;
  stoppedPlaceS: number | null;
  startMs: number;
  runTimeS: number;
  runWaitingS: number;
  holdTimeS: number;
  runEnded: boolean;
  voltageKnown: boolean;
  powerKw: number;
  lastRun: LastRunInfo | null;
  profileLengthS: number;
  placeSegment: number;
  lidOpen: boolean;
  pauseLeftS: number;
  lidTimedOut: boolean;
  lidSwitchFitted: boolean;
  faultCode: number;
  lastFaultCode: number;
  equipment: number;
  ssrReportNumber: number;
  ssrReportMs: number;
  ssrOnMs: number;
  ssrOnCurrent: number;
  // Simulator-specific fields
  isSimulator: boolean;
  timeScale: number;
}

export interface DecodedAck {
  type: 'ack';
  requestId: number;
  success: boolean;
  error: string | null;
}

export interface DecodedHistoryPoint {
  t: number;
  k: number;
  s: number;
  p: number;
  amps: number;
  c: number;
  place: number | null;
  isWaiting: boolean;
  isLidOpen: boolean;
  m?: { type: number; value: string | null };
}

export interface DecodedHistoryResponse {
  type: 'history';
  requestId: number;
  intervalMs: number;
  maxAgeMs: number;
  data: DecodedHistoryPoint[];
  startups: Startup[];
  hasMore: boolean;
}

export interface DecodedProfileInfo {
  name: string;
  size: number;
  description: string;
  lengthS: number; // 0 if it isn't a valid profile
  highestTemp: number;
  lastRun: LastRunInfo | null;
}

export interface DecodedProfileListResponse {
  type: 'profileList';
  requestId: number;
  profiles: DecodedProfileInfo[];
}

export interface DecodedProfileContentResponse {
  type: 'profileContent';
  requestId: number;
  name: string;
  content: string;
}

export interface DecodedPreferencesResponse {
  type: 'preferences';
  requestId: number;
  json: string;
}

export interface DecodedBackupResponse {
  type: 'backup';
  requestId: number;
  calibration: string;
  elements: string;
  lastRuns: string;
}

export interface DecodedDebugInfoResponse {
  type: 'debugInfo';
  requestId: number;
  json: string;
}

export interface DecodedLogInfo {
  name: string;
  size: number;
  start: string; // In UTC, or empty if unknown
}

export interface DecodedLogListResponse {
  type: 'logList';
  requestId: number;
  logs: DecodedLogInfo[];
}

export interface DecodedLogContentResponse {
  type: 'logContent';
  requestId: number;
  name: string;
  content: string;
  offset: number;
  size: number;
  startups: Startup[];
}

export interface DecodedError {
  type: 'error';
  requestId: number;
  code: number;
  message: string;
}

export type DecodedServerMessage =
  | DecodedState
  | DecodedAck
  | DecodedHistoryResponse
  | DecodedProfileListResponse
  | DecodedProfileContentResponse
  | DecodedPreferencesResponse
  | DecodedBackupResponse
  | DecodedDebugInfoResponse
  | DecodedLogListResponse
  | DecodedLogContentResponse
  | DecodedError;

// =============================================================================
// Encoding Functions (Client → Server)
// =============================================================================

function createEnvelope(
  builder: flatbuffers.Builder,
  requestId: number,
  messageType: ClientMessage,
  messageOffset: flatbuffers.Offset
): Uint8Array {
  const envelope = ClientEnvelope.createClientEnvelope(
    builder,
    requestId,
    messageType,
    messageOffset
  );
  builder.finish(envelope);
  return builder.asUint8Array();
}

// Commands

export function encodeStartCommand(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  StartCommand.startStartCommand(builder);
  const cmd = StartCommand.endStartCommand(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.StartCommand, cmd);
}

export function encodeStopCommand(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  StopCommand.startStopCommand(builder);
  const cmd = StopCommand.endStopCommand(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.StopCommand, cmd);
}

/** Move to a place in the loaded profile, in seconds from its start */
export function encodeJumpCommand(seconds: number): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  JumpCommand.startJumpCommand(builder);
  JumpCommand.addSeconds(builder, seconds);
  const cmd = JumpCommand.endJumpCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.JumpCommand, cmd);
}

export function encodeLoadCommand(profile: string): Uint8Array {
  const builder = new flatbuffers.Builder(128);
  
  const profileOffset = builder.createString(profile);
  
  LoadCommand.startLoadCommand(builder);
  LoadCommand.addProfile(builder, profileOffset);
  const cmd = LoadCommand.endLoadCommand(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.LoadCommand, cmd);
}

export function encodeUnloadCommand(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  UnloadCommand.startUnloadCommand(builder);
  const cmd = UnloadCommand.endUnloadCommand(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.UnloadCommand, cmd);
}

export function encodeSetTempCommand(temperature: number): Uint8Array {
  const builder = new flatbuffers.Builder(48);
  
  SetTempCommand.startSetTempCommand(builder);
  SetTempCommand.addTemperature(builder, temperature);
  const cmd = SetTempCommand.endSetTempCommand(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetTempCommand, cmd);
}

export function encodeSetModeCommand(mode: number): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  SetModeCommand.startSetModeCommand(builder);
  SetModeCommand.addMode(builder, mode);
  const cmd = SetModeCommand.endSetModeCommand(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetModeCommand, cmd);
}

export function encodeSetTimeScaleCommand(timeScale: number): Uint8Array {
  const builder = new flatbuffers.Builder(48);
  
  SetTimeScaleCommand.startSetTimeScaleCommand(builder);
  SetTimeScaleCommand.addTimeScale(builder, timeScale);
  const cmd = SetTimeScaleCommand.endSetTimeScaleCommand(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetTimeScaleCommand, cmd);
}

export function encodeClearFaultCommand(): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  ClearFaultCommand.startClearFaultCommand(builder);
  const cmd = ClearFaultCommand.endClearFaultCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.ClearFaultCommand, cmd);
}

export function encodeCalibrateCurrentCommand(current: number): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  CalibrateCurrentCommand.startCalibrateCurrentCommand(builder);
  CalibrateCurrentCommand.addCurrent(builder, current);
  const cmd = CalibrateCurrentCommand.endCalibrateCurrentCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.CalibrateCurrentCommand, cmd);
}

export function encodeLearnCurrentCommand(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  return createEnvelope(builder, getNextRequestId(), ClientMessage.LearnCurrentCommand, LearnCurrentCommand.createLearnCurrentCommand(builder));
}

export function encodeDismissDriftCommand(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  return createEnvelope(builder, getNextRequestId(), ClientMessage.DismissDriftCommand, DismissDriftCommand.createDismissDriftCommand(builder));
}

export function encodeSetSimulatedConditionCommand(condition: number, value: number): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  const cmd = SetSimulatedConditionCommand.createSetSimulatedConditionCommand(builder, condition, value);
  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetSimulatedConditionCommand, cmd);
}

export function encodeSetSimulatedFaultCommand(fault: number, active: boolean): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  SetSimulatedFaultCommand.startSetSimulatedFaultCommand(builder);
  SetSimulatedFaultCommand.addFault(builder, fault);
  SetSimulatedFaultCommand.addActive(builder, active);
  const cmd = SetSimulatedFaultCommand.endSetSimulatedFaultCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetSimulatedFaultCommand, cmd);
}

export function encodePressButtonCommand(isOn: boolean): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  PressButtonCommand.startPressButtonCommand(builder);
  PressButtonCommand.addButton(builder, isOn ? FurnaceButton.On : FurnaceButton.Off);
  const cmd = PressButtonCommand.endPressButtonCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.PressButtonCommand, cmd);
}

export function encodeSetLidCommand(isOpen: boolean): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  SetLidCommand.startSetLidCommand(builder);
  SetLidCommand.addOpen(builder, isOpen);
  const cmd = SetLidCommand.endSetLidCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetLidCommand, cmd);
}

export function encodeSetInternetCommand(isConnected: boolean): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  SetInternetCommand.startSetInternetCommand(builder);
  SetInternetCommand.addConnected(builder, isConnected);
  const cmd = SetInternetCommand.endSetInternetCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetInternetCommand, cmd);
}

export function encodeSetClockCommand(timeMs: number): Uint8Array {
  const builder = new flatbuffers.Builder(32);

  SetClockCommand.startSetClockCommand(builder);
  SetClockCommand.addTimeMs(builder, BigInt(timeMs));
  const cmd = SetClockCommand.endSetClockCommand(builder);

  return createEnvelope(builder, getNextRequestId(), ClientMessage.SetClockCommand, cmd);
}

// Requests

export function encodeHistoryRequest(after?: number, limit?: number): Uint8Array {
  const builder = new flatbuffers.Builder(64);
  
  HistoryRequest.startHistoryRequest(builder);
  if (after !== undefined) HistoryRequest.addAfterS(builder, after);
  if (limit !== undefined) HistoryRequest.addLimit(builder, limit);
  const req = HistoryRequest.endHistoryRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.HistoryRequest, req);
}

export function encodeListProfilesRequest(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  ListProfilesRequest.startListProfilesRequest(builder);
  const req = ListProfilesRequest.endListProfilesRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.ListProfilesRequest, req);
}

export function encodeGetProfileRequest(name: string): Uint8Array {
  const builder = new flatbuffers.Builder(128);
  
  const nameOffset = builder.createString(name);
  
  GetProfileRequest.startGetProfileRequest(builder);
  GetProfileRequest.addName(builder, nameOffset);
  const req = GetProfileRequest.endGetProfileRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.GetProfileRequest, req);
}

export function encodeSaveProfileRequest(name: string, content: string): Uint8Array {
  const builder = new flatbuffers.Builder(content.length + 256);
  
  const nameOffset = builder.createString(name);
  const contentOffset = builder.createString(content);
  
  SaveProfileRequest.startSaveProfileRequest(builder);
  SaveProfileRequest.addName(builder, nameOffset);
  SaveProfileRequest.addContent(builder, contentOffset);
  const req = SaveProfileRequest.endSaveProfileRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.SaveProfileRequest, req);
}

export function encodeDeleteProfileRequest(name: string): Uint8Array {
  const builder = new flatbuffers.Builder(128);
  
  const nameOffset = builder.createString(name);
  
  DeleteProfileRequest.startDeleteProfileRequest(builder);
  DeleteProfileRequest.addName(builder, nameOffset);
  const req = DeleteProfileRequest.endDeleteProfileRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.DeleteProfileRequest, req);
}

export function encodeGetPreferencesRequest(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  GetPreferencesRequest.startGetPreferencesRequest(builder);
  const req = GetPreferencesRequest.endGetPreferencesRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.GetPreferencesRequest, req);
}

export function encodeSavePreferencesRequest(json: string): Uint8Array {
  const builder = new flatbuffers.Builder(json.length + 128);
  
  const jsonOffset = builder.createString(json);
  
  SavePreferencesRequest.startSavePreferencesRequest(builder);
  SavePreferencesRequest.addJson(builder, jsonOffset);
  const req = SavePreferencesRequest.endSavePreferencesRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.SavePreferencesRequest, req);
}

export function encodeGetBackupRequest(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  return createEnvelope(builder, getNextRequestId(), ClientMessage.GetBackupRequest, GetBackupRequest.createGetBackupRequest(builder));
}

export function encodeRestoreBackupRequest(preferences: string, parts: { calibration: string; elements: string; lastRuns: string }, isCheckOnly: boolean): Uint8Array {
  const builder = new flatbuffers.Builder(4096);
  const [json, calibration, elements, lastRuns] = [preferences, parts.calibration, parts.elements, parts.lastRuns].map(text => builder.createString(text));
  const request = RestoreBackupRequest.createRestoreBackupRequest(builder, json, calibration, elements, lastRuns, isCheckOnly);
  return createEnvelope(builder, getNextRequestId(), ClientMessage.RestoreBackupRequest, request);
}

export function encodeGetDebugInfoRequest(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  GetDebugInfoRequest.startGetDebugInfoRequest(builder);
  const req = GetDebugInfoRequest.endGetDebugInfoRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.GetDebugInfoRequest, req);
}

export function encodeListLogsRequest(): Uint8Array {
  const builder = new flatbuffers.Builder(32);
  
  ListLogsRequest.startListLogsRequest(builder);
  const req = ListLogsRequest.endListLogsRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.ListLogsRequest, req);
}

export function encodeGetLogRequest(name: string, offset = 0): Uint8Array {
  const builder = new flatbuffers.Builder(128);
  
  const nameOffset = builder.createString(name);
  
  GetLogRequest.startGetLogRequest(builder);
  GetLogRequest.addName(builder, nameOffset);
  GetLogRequest.addOffset(builder, offset);
  const req = GetLogRequest.endGetLogRequest(builder);
  
  return createEnvelope(builder, getNextRequestId(), ClientMessage.GetLogRequest, req);
}

// =============================================================================
// Decoding Functions (Server → Client)
// =============================================================================

function decodeState(state: State): DecodedState {
  return {
    type: 'state',
    mode: state.mode(),
    profileState: state.profileState(),
    manualState: state.manualState(),
    profileName: state.profileName(),
    kilnTemp: state.kilnTemp(),
    setTemp: state.setTemp(),
    boardTemp: state.boardTemp(),
    caseTemp: state.caseTemp(),
    heatPercent: state.heatPercent(),
    tempChange: state.tempChange(),
    step: state.step(),
    progStartMs: state.progStartMs(),
    progEndMs: state.progEndMs(),
    currTimeMs: Number(state.currTimeMs()),
    clockMs: Number(state.clockMs()),
    timeSource: state.timeSource(),
    simulatedInternet: state.simulatedInternet(),
    errorMessage: state.errorMessage(),
    allowedCommands: state.allowedCommands(),
    waitingForTemperature: state.waitingForTemperature(),
    heaterContactorClosed: state.heaterContactorClosed(),
    mainContactorClosed: state.mainContactorClosed(),
    elementCurrent: state.elementCurrent(),
    currentCalibrated: state.currentCalibrated(),
    learningCurrent: state.learningCurrent(),
    ageingPercent: state.ageingPercent(),
    driftPercent: state.driftPercent(),
    simulatedFaults: state.simulatedFaults(),
    simulatedConditions: Array.from(state.simulatedConditionsArray() ?? []),
    selfTestStep: state.selfTestStep(),
    energyKwh: state.energyKwh(),
    isRestored: state.isRestored(),
    restoredKilnTemp: state.restoredKilnTemp(),
    placeS: state.placeS(),
    stoppedPlaceS: state.hasStoppedPlace() ? state.stoppedPlaceS() : null,
    startMs: Number(state.startMs()),
    runTimeS: state.runTimeS(),
    runWaitingS: state.runWaitingS(),
    holdTimeS: state.holdTimeS(),
    runEnded: state.runEnded(),
    voltageKnown: state.voltageKnown(),
    powerKw: state.powerKw(),
    lastRun: decodeLastRun(state.lastRun()),
    profileLengthS: state.profileLengthS(),
    placeSegment: state.placeSegment(),
    lidOpen: state.lidOpen(),
    pauseLeftS: state.pauseLeftS(),
    lidTimedOut: state.lidTimedOut(),
    lidSwitchFitted: state.lidSwitchFitted(),
    faultCode: state.faultCode(),
    lastFaultCode: state.lastFaultCode(),
    equipment: state.equipment(),
    ssrReportNumber: state.ssrReportNumber(),
    ssrReportMs: state.ssrReportMs(),
    ssrOnMs: state.ssrOnMs(),
    ssrOnCurrent: state.ssrOnCurrent(),
    isSimulator: state.isSimulator(),
    timeScale: state.timeScale(),
  };
}

function decodeAck(ack: Ack, requestId: number): DecodedAck {
  return {
    type: 'ack',
    requestId,
    success: ack.success(),
    error: ack.error(),
  };
}

function decodeStartups(resp: { startupsLength(): number; startups(i: number): FbStartup | null }): Startup[] {
  return Array.from({ length: resp.startupsLength() }, (_, i) => resp.startups(i))
    .filter(startup => startup !== null)
    .map(startup => ({ start: startup.startS(), zeroMs: Number(startup.zeroMs()) }));
}

function decodeHistoryResponse(resp: HistoryResponse, requestId: number): DecodedHistoryResponse {
  const data: DecodedHistoryPoint[] = [];
  const len = resp.dataLength();
  
  for (let i = 0; i < len; i++) {
    const point = resp.data(i);
    if (point) {
      const decoded: DecodedHistoryPoint = {
        t: point.clockS(),
        k: point.kilnTemp(),
        s: point.setTemp(),
        p: point.heatPercent(),
        amps: point.elementCurrent(),
        c: point.caseTemp(),
        place: point.hasPlace() ? point.placeS() : null,
        isWaiting: point.waiting(),
        isLidOpen: point.lidOpen(),
      };
      
      const markerValue = point.markerValue();
      if (markerValue !== null) { // Check if marker exists
        decoded.m = {
          type: point.markerType() as number,
          value: markerValue,
        };
      }
      
      data.push(decoded);
    }
  }
  
  return {
    type: 'history',
    requestId,
    intervalMs: resp.intervalMs(),
    maxAgeMs: resp.maxAgeMs(),
    data,
    startups: decodeStartups(resp),
    hasMore: resp.hasMore(),
  };
}

function decodeLastRun(run: LastRun | null): LastRunInfo | null {
  return run && {
    seconds: run.timeS(),
    energyKwh: run.hasEnergy() ? run.energyKwh() : null,
    endMs: Number(run.endMs()),
    isEdited: run.edited(),
  };
}

function decodeProfileListResponse(resp: ProfileListResponse, requestId: number): DecodedProfileListResponse {
  const profiles: DecodedProfileInfo[] = [];
  const len = resp.profilesLength();
  
  for (let i = 0; i < len; i++) {
    const prog = resp.profiles(i);
    if (prog) {
      profiles.push({
        name: prog.name() || '',
        size: prog.size(),
        description: prog.description() || '',
        lengthS: prog.lengthS(),
        highestTemp: prog.highestTemp(),
        lastRun: decodeLastRun(prog.lastRun()),
      });
    }
  }
  
  return {
    type: 'profileList',
    requestId,
    profiles,
  };
}

function decodeProfileContentResponse(resp: ProfileContentResponse, requestId: number): DecodedProfileContentResponse {
  return {
    type: 'profileContent',
    requestId,
    name: resp.name() || '',
    content: resp.content() || '',
  };
}

function decodePreferencesResponse(resp: PreferencesResponse, requestId: number): DecodedPreferencesResponse {
  return {
    type: 'preferences',
    requestId,
    json: resp.json() || '{}',
  };
}

function decodeDebugInfoResponse(resp: DebugInfoResponse, requestId: number): DecodedDebugInfoResponse {
  return {
    type: 'debugInfo',
    requestId,
    json: resp.json() || '{}',
  };
}

function decodeLogListResponse(resp: LogListResponse, requestId: number): DecodedLogListResponse {
  const logs: DecodedLogInfo[] = [];
  const len = resp.logsLength();
  
  for (let i = 0; i < len; i++) {
    const log = resp.logs(i);
    if (log) {
      logs.push({
        name: log.name() || '',
        size: log.size(),
        start: log.start() || '',
      });
    }
  }
  
  return {
    type: 'logList',
    requestId,
    logs,
  };
}

function decodeLogContentResponse(resp: LogContentResponse, requestId: number): DecodedLogContentResponse {
  return {
    type: 'logContent',
    requestId,
    name: resp.name() || '',
    content: resp.content() || '',
    offset: resp.offset(),
    size: resp.size(),
    startups: decodeStartups(resp),
  };
}

function decodeError(err: FbError, requestId: number): DecodedError {
  return {
    type: 'error',
    requestId,
    code: err.code(),
    message: err.message() || 'Unknown error',
  };
}

/**
 * Decode a binary WebSocket message from the server
 */
export function decodeServerMessage(data: ArrayBuffer): DecodedServerMessage | null {
  const buf = new flatbuffers.ByteBuffer(new Uint8Array(data));
  const envelope = ServerEnvelope.getRootAsServerEnvelope(buf);
  
  const requestId = envelope.requestId();
  const messageType = envelope.messageType();
  
  switch (messageType) {
    case ServerMessage.State: {
      const state = envelope.message(new State());
      if (state) return decodeState(state);
      break;
    }
    case ServerMessage.Ack: {
      const ack = envelope.message(new Ack());
      if (ack) return decodeAck(ack, requestId);
      break;
    }
    case ServerMessage.HistoryResponse: {
      const resp = envelope.message(new HistoryResponse());
      if (resp) return decodeHistoryResponse(resp, requestId);
      break;
    }
    case ServerMessage.ProfileListResponse: {
      const resp = envelope.message(new ProfileListResponse());
      if (resp) return decodeProfileListResponse(resp, requestId);
      break;
    }
    case ServerMessage.ProfileContentResponse: {
      const resp = envelope.message(new ProfileContentResponse());
      if (resp) return decodeProfileContentResponse(resp, requestId);
      break;
    }
    case ServerMessage.PreferencesResponse: {
      const resp = envelope.message(new PreferencesResponse());
      if (resp) return decodePreferencesResponse(resp, requestId);
      break;
    }
    case ServerMessage.BackupResponse: {
      const resp = envelope.message(new BackupResponse());
      if (resp) return { type: 'backup', requestId, calibration: resp.calibration() || '', elements: resp.elements() || '', lastRuns: resp.lastRuns() || '' };
      break;
    }
    case ServerMessage.DebugInfoResponse: {
      const resp = envelope.message(new DebugInfoResponse());
      if (resp) return decodeDebugInfoResponse(resp, requestId);
      break;
    }
    case ServerMessage.LogListResponse: {
      const resp = envelope.message(new LogListResponse());
      if (resp) return decodeLogListResponse(resp, requestId);
      break;
    }
    case ServerMessage.LogContentResponse: {
      const resp = envelope.message(new LogContentResponse());
      if (resp) return decodeLogContentResponse(resp, requestId);
      break;
    }
    case ServerMessage.Error: {
      const err = envelope.message(new FbError());
      if (err) return decodeError(err, requestId);
      break;
    }
  }
  
  return null;
}

/**
 * Send a request and wait for response with matching request_id
 */
export class RequestTimeout extends Error {}

export function sendRequest(
  ws: WebSocket,
  encodedMessage: Uint8Array,
  timeoutMs = 10000
): Promise<DecodedServerMessage> {
  return new Promise((resolve, reject) => {
    // Extract request_id from the encoded message
    const buf = new flatbuffers.ByteBuffer(encodedMessage);
    const envelope = ClientEnvelope.getRootAsClientEnvelope(buf);
    const requestId = envelope.requestId();
    
    const timeout = setTimeout(() => {
      pendingRequests.delete(requestId);
      reject(new RequestTimeout(`Request ${requestId} timed out`));
    }, timeoutMs);
    
    registerPendingRequest(requestId, (response) => {
      clearTimeout(timeout);
      if (response.type === 'error') {
        reject(new Error(response.message));
      } else if (response.type === 'ack' && !response.success) {
        reject(new Error(response.error || say('The furnace refused the request.')));
      } else {
        resolve(response);
      }
    });
    
    ws.send(encodedMessage);
  });
}

