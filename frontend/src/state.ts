// Global application state

import type { FurnaceState, EditorState, ChartData, ProfileCurve, PreferencesMap } from './types/state.js';

// WebSocket connection
export let ws: WebSocket | null = null;
export function setWs(socket: WebSocket | null) { ws = socket; }

// Furnace state from backend
export let state = {} as FurnaceState;
export function setState(newState: FurnaceState) { state = newState; }

// Preferences
export let preferences: PreferencesMap = {};
export function setPreferences(prefs: PreferencesMap) { preferences = prefs; }

// Editor state
export let editorState: EditorState = { filename: '', isNew: false, savedContent: '' };
export function setEditorState(newState: EditorState) { editorState = newState; }

// Chart instance
declare const uPlot: typeof import('./types/uplot');
export let chart: InstanceType<typeof uPlot> | null = null;
export function setChart(c: InstanceType<typeof uPlot> | null) { chart = c; }

export let chartInitializing = false;
export function setChartInitializing(v: boolean) { chartInitializing = v; }

export const chartData: ChartData = {
  timestamps: [],
  kilnTemps: [],
  setTemps: [],
  envTemps: [],
  caseTemps: [],
  markers: [],
};

export const CHART_MAX_POINTS = 8640; // 24h at 10s intervals
export const CHART_MIN_WINDOW = 30 * 60; // 30 minutes minimum zoom

// Chart zoom/pan state
export let autoScrollEnabled = true;
export function setAutoScrollEnabled(v: boolean) { autoScrollEnabled = v; }

// Profile line state
export let profileCurve: ProfileCurve | null = null;
export function setProfileCurve(p: ProfileCurve | null) { profileCurve = p; }

export let profileCurveLocked = false;
export function setProfileCurveLocked(v: boolean) { profileCurveLocked = v; }

// Whether readings are arriving now
export let isOnline = false;
export function setIsOnline(v: boolean) { isOnline = v; }

// When Stop was pressed, until the furnace confirms it
export let stopPressedAt: Date | null = null;
export function setStopPressedAt(v: Date | null) { stopPressedAt = v; }

// Whether the furnace accepts a profile now
export let isLoadAllowed = false;
export function setIsLoadAllowed(v: boolean) { isLoadAllowed = v; }

// Preview chart caches
export const previewCharts = new Map<string, InstanceType<typeof uPlot>>();
export const previewCache = new Map<string, string>();

// Connection state
export let manualDisconnect = false;
export function setManualDisconnect(v: boolean) { manualDisconnect = v; }

export let reconnectTimeout: number | null = null;
export function setReconnectTimeout(v: number | null) { reconnectTimeout = v; }

export const RECONNECT_INTERVAL_MS = 3000;
// The furnace sends its state twice a second, so a longer silence means it's gone without closing the connection
export const SILENCE_TIMEOUT_MS = 10000;

// WebSocket log state
export let wsLogEnabled = false;
export function setWsLogEnabled(v: boolean) { wsLogEnabled = v; }

// Simulator state
export let isSimulator = false;
export function setIsSimulator(v: boolean) { isSimulator = v; }

export let timeScale = 1.0;
export function setTimeScale(v: number) { timeScale = v; }

export let simulatedNow: number | null = null;
export function setSimulatedNow(v: number | null) { simulatedNow = v; }

// Reset chart data for fresh start
export function resetChartData() {
  chartData.timestamps = [];
  chartData.kilnTemps = [];
  chartData.setTemps = [];
  chartData.envTemps = [];
  chartData.caseTemps = [];
  chartData.markers = [];
}

