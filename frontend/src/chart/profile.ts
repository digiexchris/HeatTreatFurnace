// Profile line handling for chart

import {
  ws, state,
  setProfileCurve,
} from '../state.js';
import { getErrorMessage } from '../utils.js';
import { buildCurve, parseProfile } from '../profile.js';
import { updateChartData } from './dashboard.js';
import { updateJump } from './jump.js';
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
    const profile = parseProfile(resp.content);
    const { minutes: times, temps } = buildCurve(profile);
    const durationMinutes = times[times.length - 1];

    setProfileCurve({ name: profileName, durationMinutes, times, temps, segments: profile.steps });

    console.log('Loaded profile line:', profileName, 'duration:', durationMinutes, 'min', 'points:', times.length);
    updateChartData();
    updateJump();
  } catch (err) {
    console.warn('Failed to load profile line:', getErrorMessage(err));
    setProfileCurve(null);
  }
}

// The profile last requested, so a failed request isn't repeated on every update
let requestedProfile: string | null = null;

/** Fetch it again with the next state */
export function forgetProfileCurve() {
  requestedProfile = null;
  setProfileCurve(null);
}

export function handleProfileCurveUpdate() {
  const profileName = state.profile_name;

  if (state.mode !== 2 || !profileName || state.profile_state === 0) {
    setProfileCurve(null);
      requestedProfile = null;
    return;
  }

  if (profileName !== requestedProfile) {
    requestedProfile = profileName;
    setProfileCurve(null);
    void loadProfileCurve(profileName);
  }
}
