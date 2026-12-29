// Backs up everything except the logs to one file, and restores it

import { say } from '../equipment.js';
import {
  encodeGetBackupRequest,
  encodeGetPreferencesRequest,
  encodeGetProfileRequest,
  encodeListProfilesRequest,
  encodeRestoreBackupRequest,
  encodeSaveProfileRequest,
  sendRequest,
} from '../flatbuffers.js';
import type { DecodedBackupResponse, DecodedPreferencesResponse, DecodedProfileContentResponse, DecodedProfileListResponse } from '../flatbuffers.js';
import { parseProfile } from '../profile.js';
import { SETTING_GROUPS } from '../settings.js';
import { previewCache, ws } from '../state.js';
import { ask } from '../ui/ask.js';
import { getErrorMessage, NOT_CONNECTED, saveFile, toTitle } from '../utils.js';
import { loadPreferences, useLabels } from './preferences.js';
import { loadProfileList, loadProfileSelect } from './profiles.js';

const FORMAT = 1;
const MAX_FILE_SIZE = 2e6;
const MAX_PROFILES = 32;
const MAX_PROFILE_SIZE = 10240;
const PROFILE_NAME = /^(?![. ])[A-Za-z0-9._\- ]{1,59}\.json$/;

type Measurements = Pick<DecodedBackupResponse, 'calibration' | 'elements' | 'lastRuns'>;

export interface Backup {
  type: 'heat-treat-backup';
  format: number;
  created: string;
  /** Without passwords */
  preferences: Record<string, string>;
  /** By file name */
  profiles: Record<string, unknown>;
  /** The furnace's own text, with checksums */
  measurements: Measurements;
}

function getSocket(): WebSocket {
  if (!ws || ws.readyState !== WebSocket.OPEN) throw new Error(say(NOT_CONNECTED));
  return ws;
}

function showResult(message: string, isError = false) {
  const result = document.getElementById('backupResult')!;
  result.textContent = message;
  result.classList.toggle('problem', isError);
}

function setBusy(isBusy: boolean) {
  for (const id of ['backupBtn', 'restoreBtn']) (document.getElementById(id) as HTMLButtonElement).disabled = isBusy;
}

async function getPreferences(socket: WebSocket): Promise<Record<string, string>> {
  const { json } = await sendRequest(socket, encodeGetPreferencesRequest()) as DecodedPreferencesResponse;
  return Object.fromEntries(Object.entries(JSON.parse(json) as Record<string, unknown>).map(([name, value]) => [name, String(value)]));
}

async function getProfileNames(socket: WebSocket): Promise<string[]> {
  const { profiles } = await sendRequest(socket, encodeListProfilesRequest()) as DecodedProfileListResponse;
  return profiles.map(profile => profile.name);
}

export async function downloadBackup() {
  setBusy(true);
  showResult('Reading everything...');
  try {
    const socket = getSocket();
    const preferences = await getPreferences(socket);
    const { calibration, elements, lastRuns } = await sendRequest(socket, encodeGetBackupRequest()) as DecodedBackupResponse;
    const profiles: Record<string, unknown> = {};
    const unreadable: string[] = [];
    for (const name of await getProfileNames(socket)) {
      try {
        const { content } = await sendRequest(socket, encodeGetProfileRequest(name)) as DecodedProfileContentResponse;
        parseProfile(content);
        profiles[name] = JSON.parse(content);
      } catch (err) {
        if (socket.readyState !== WebSocket.OPEN) throw err;
        unreadable.push(toTitle(name));
      }
    }
    const now = new Date();
    const backup: Backup = {
      type: 'heat-treat-backup', format: FORMAT, created: now.toISOString(),
      preferences: Object.fromEntries(Object.entries(preferences).filter(([name]) => !name.includes('Password'))),
      profiles, measurements: { calibration, elements, lastRuns },
    };
    const day = [now.getFullYear(), now.getMonth() + 1, now.getDate()].map(part => String(part).padStart(2, '0')).join('-');
    saveFile(`backup-${day}.json`, JSON.stringify(backup, null, 2), 'application/json');
    showResult(unreadable.length ? `Downloaded, but without these profiles, which can't be read: ${unreadable.join(', ')}.` : '', unreadable.length > 0);
  } catch (err) {
    showResult(`The backup wasn't downloaded. ${getErrorMessage(err)}`, true);
  } finally {
    setBusy(false);
  }
}

const isObject = (value: unknown): value is Record<string, unknown> => typeof value === 'object' && value !== null && !Array.isArray(value);

/** Throws an error that says what's wrong */
export function parseBackup(text: string): Backup {
  let data: unknown;
  try {
    data = JSON.parse(text);
  } catch {
    throw new Error("It isn't a backup, or it's damaged.");
  }
  if (!isObject(data) || data.type !== 'heat-treat-backup') throw new Error("It isn't a backup.");
  if (data.format !== FORMAT) throw new Error('It was made by a newer version. Update the firmware first.');
  const { preferences, profiles, measurements } = data;
  if (!isObject(preferences) || !isObject(profiles) || !isObject(measurements)
    || ![measurements.calibration, measurements.elements, measurements.lastRuns].every(part => typeof part === 'string')) {
    throw new Error('Part of it is missing.');
  }
  for (const [name, profile] of Object.entries(profiles)) {
    if (!PROFILE_NAME.test(name)) throw new Error(`"${name}" can't be used as a profile's name.`);
    try {
      parseProfile(writeText(profile));
    } catch (err) {
      throw new Error(`Profile ${toTitle(name)}: ${getErrorMessage(err)}`);
    }
  }
  return data as unknown as Backup;
}

/** Easy to read if there's room */
function writeText(profile: unknown): string {
  const text = JSON.stringify(profile, null, 2);
  return text.length > MAX_PROFILE_SIZE ? JSON.stringify(profile) : text;
}

const isCalibrated = (backup: Backup) => /^calibrated = 1$/m.test(backup.measurements.calibration);

function confirmRestore(fileName: string, backup: Backup, stored: string[]): Promise<boolean> {
  const made = new Date(backup.created);
  const replaced = Object.keys(backup.profiles).filter(name => stored.includes(name)).map(toTitle);
  const count = replaced.length === 1 ? '1 profile' : `${replaced.length} profiles`;
  return ask("Replace your settings? This can't be undone.", [
    `This replaces all your preferences, ${isCalibrated(backup) ? 'the sensor calibration, the element current curve, ' : ''}${replaced.length ? `the last run figures, and ${count}` : 'and the last run figures'}.`,
    'To keep a copy of what you have now, press Cancel, then Download Backup.',
    `Backup: ${fileName}${Number.isNaN(made.getTime()) ? '' : `, made ${made.toLocaleString()}`}`,
    replaced.length ? `Profiles replaced: ${replaced.join(', ')}` : '',
  ].filter(Boolean).join('\n\n'), 'Replace', true);
}

export async function restoreBackup(file: File) {
  let restored = 0;
  let count = 0;
  let hasStarted = false;
  setBusy(true);
  showResult('Checking the backup...');
  try {
    const socket = getSocket();
    const backup = parseBackup(file.size > MAX_FILE_SIZE ? '' : await file.text());
    const known = await getPreferences(socket);
    const entries = Object.entries(backup.preferences).filter(([name]) => !name.includes('Password'));
    const json = JSON.stringify(Object.fromEntries(entries.filter(([name]) => name in known)));
    const notUsed = entries.map(([name]) => name).filter(name => !(name in known));
    const profiles = Object.entries(backup.profiles);
    count = profiles.length;
    const stored = await getProfileNames(socket);
    const names = new Set([...stored, ...Object.keys(backup.profiles)]);
    if (names.size > MAX_PROFILES) throw new Error(`With the profiles already stored, there would be ${names.size}. There is only room for ${MAX_PROFILES}, so delete some first.`);

    // The furnace checks everything before anything changes
    const check = () => sendRequest(socket, encodeRestoreBackupRequest(json, backup.measurements, true));
    await check();
    showResult('');
    if (!await confirmRestore(file.name, backup, stored)) {
      showResult('Restore cancelled. Nothing has changed.');
      setBusy(false);
      return;
    }
    // Heating may have started while the question was open
    await check();
    showResult('Restoring...');
    hasStarted = true;
    for (const [name, profile] of profiles) {
      await sendRequest(socket, encodeSaveProfileRequest(name, writeText(profile)));
      previewCache.delete(name);
      restored++;
    }
    await sendRequest(socket, encodeRestoreBackupRequest(json, backup.measurements, false));

    showResult([
      say(`Restored the preferences, ${count} ${count === 1 ? 'profile' : 'profiles'}, ${isCalibrated(backup) ? 'sensor calibration, element current curve, ' : ''}and last runs.`),
      isCalibrated(backup) ? '' : say('The backup has no sensor calibration, so nothing about the current sensor or elements changed.'),
      say("Passwords aren't in a backup, so the furnace kept the ones it had. If this is a new controller, set them above."),
      notUsed.length ? `Not used, because this version doesn't have them: ${notUsed.join(', ')}.` : '',
    ].filter(Boolean).join('\n'));
  } catch (err) {
    const reason = useLabels(getErrorMessage(err), SETTING_GROUPS.flatMap(group => group.settings));
    showResult(hasStarted ? `Only part of the backup was restored: ${restored} of ${count} profiles, and not the preferences or measurements. ${reason} Restore it again to finish.`
      : `${file.name} wasn't restored, and nothing has changed. ${reason}`, true);
  }
  setBusy(false);
  if (hasStarted) await Promise.all([loadPreferences(), loadProfileSelect(), loadProfileList()]);
}

export function initBackup() {
  const box = document.getElementById('restoreFile') as HTMLInputElement;
  box.addEventListener('change', () => {
    const file = box.files?.[0];
    if (file) void restoreBackup(file).finally(() => { box.value = ''; });
  });
}
