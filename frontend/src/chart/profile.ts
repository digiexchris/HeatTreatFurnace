// Profile line handling for chart

import {
  ws, state,
  profileCurve, setProfileCurve,
  profileCurveLocked, setProfileCurveLocked,
} from '../state.js';
import { getErrorMessage, timeToSeconds } from '../utils.js';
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

    // Start at current kiln temperature - the first segment will ramp from here
    const startTemp = state.kiln_temp ?? 0;
    const times: number[] = [0];
    const temps: number[] = [startTemp];
    let elapsed = 0;
    let currentTemp = startTemp;

    for (const segment of segments) {
      const target = segment.target ?? currentTemp;
      const rampSeconds = timeToSeconds(segment.ramp_time);

      if (rampSeconds > 0) {
        // Ramp phase: add point at end of ramp
        elapsed += rampSeconds;
        times.push(elapsed / 60);
        temps.push(target);
      } else if (target !== currentTemp) {
        // No ramp time but target changed: instant jump to new target
        times.push(elapsed / 60);
        temps.push(target);
      }

      currentTemp = target;
      const dwellSeconds = timeToSeconds(segment.dwell_time);

      if (dwellSeconds > 0) {
        // Dwell phase: add point at end of dwell (same temp)
        elapsed += dwellSeconds;
        times.push(elapsed / 60);
        temps.push(target);
      }
    }

    setProfileCurve({
      name: profileName,
      startTime: null,
      durationMinutes: elapsed / 60,
      times,
      temps,
    });

    console.log('Loaded profile line:', profileName, 'duration:', elapsed / 60, 'min', 'points:', times.length);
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
    // Profile loaded but not started - anchor to current time (follows "now")
    anchorTime = getNowSeconds();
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
