// Profile line handling for chart

import {
  ws, state,
  profileCurve, setProfileCurve,
  profileCurveLocked, setProfileCurveLocked,
} from '../state.js';
import { getErrorMessage, buildCurve, timeToSeconds, DEFAULT_START_TEMP } from '../utils.js';
import type { Segment } from '../utils.js';
import { updateChartData, getNowSeconds } from './dashboard.js';
import {
  encodeGetProfileRequest,
  sendRequest,
  DecodedProfileContentResponse,
} from '../flatbuffers.js';

export async function loadProfileCurve(profileName: string | null) {
  if (!profileName || profileName === '(manual hold)') {
    setProfileCurve(null);
    updateChartData();
    return;
  }

  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      console.warn('Not connected, cannot load profile line');
      return;
    }
    const resp = await sendRequest(ws, encodeGetProfileRequest(profileName)) as DecodedProfileContentResponse;
    const content = resp.content;

    const profile = JSON.parse(content);
    const segments = profile.segments || [];

    if (!segments.length) {
      setProfileCurve(null);
      updateChartData();
      return;
    }

    const { minutes: times, temps } = buildCurve(segments, profile.start_temp ?? DEFAULT_START_TEMP);
    const durationMinutes = times[times.length - 1];

    setProfileCurve({
      name: profileName,
      startTime: null,
      durationMinutes,
      times,
      temps,
      segments: segments.map((segment: Segment) => ({
        target: segment.target ?? 0,
        ramp: timeToSeconds(segment.ramp_time),
        dwell: timeToSeconds(segment.dwell_time),
      })),
    });

    console.log('Loaded profile line:', profileName, 'duration:', durationMinutes, 'min', 'points:', times.length);
    updateChartData();
  } catch (err) {
    console.warn('Failed to load profile line:', getErrorMessage(err));
    setProfileCurve(null);
  }
}

export function buildProfileChartData(targetTimestamps: number[]): (number | null)[] {
  if (!profileCurve || !profileCurve.times.length) {
    return new Array(targetTimestamps.length).fill(null);
  }

  let anchorTime: number;
  if (profileCurveLocked && profileCurve.startTime) {
    // Profile has been started - anchor to the actual start time
    anchorTime = profileCurve.startTime;
  } else {
    // Not running, so the place that Start begins from follows "now"
    anchorTime = getNowSeconds() - (state.place_s || 0);
  }

  const profileTimes = profileCurve.times;
  const profileTemps = profileCurve.temps;

  const profileTimestamps = profileTimes.map((m: number) => anchorTime + m * 60);
  const profileStart = profileTimestamps[0];
  const profileEnd = profileTimestamps[profileTimestamps.length - 1];

  return targetTimestamps.map(t => {
    if (t < profileStart || t > profileEnd) return null;

    for (let i = 0; i < profileTimestamps.length - 1; i++) {
      if (t >= profileTimestamps[i] && t <= profileTimestamps[i + 1]) {
        const t0 = profileTimestamps[i];
        const t1 = profileTimestamps[i + 1];
        const v0 = profileTemps[i];
        const v1 = profileTemps[i + 1];
        const pct = (t - t0) / (t1 - t0);
        return v0 + (v1 - v0) * pct;
      }
    }
    return null;
  });
}

// The profile whose profile was last requested, so a failed request isn't repeated on every update
let requestedProfile: string | null = null;

/** Fetch it again with the next state */
export function forgetProfileCurve() {
  requestedProfile = null;
  setProfileCurve(null);
  setProfileCurveLocked(false);
}

export function handleProfileCurveUpdate() {
  const profileName = state.profile_name;

  if (state.mode !== 2 || !profileName || state.profile_state === 0) {
    setProfileCurve(null);
    setProfileCurveLocked(false);
    requestedProfile = null;
    return;
  }

  if (profileName !== requestedProfile || !profileCurve) {
    if (profileName !== requestedProfile) {
      requestedProfile = profileName;
      setProfileCurve(null);
      setProfileCurveLocked(false);
      void loadProfileCurve(profileName);
    }
    return;
  }

  // While a run is in progress, the furnace moves the start time to match the time actually completed.
  // It has none once the run ends, so a completed profile stays where it was
  if (state.prog_start) {
    setProfileCurve({ ...profileCurve, startTime: new Date(state.prog_start).getTime() / 1000 });
    setProfileCurveLocked(true);
  } else if (state.profile_state !== 4) {
    setProfileCurveLocked(false);
  }
}
