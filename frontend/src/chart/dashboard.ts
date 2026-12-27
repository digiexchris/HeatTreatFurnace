// Dashboard temperature chart

import {
  chart, setChart, chartInitializing, setChartInitializing,
  chartData, CHART_MIN_WINDOW,
  autoScrollEnabled, setAutoScrollEnabled,
  profileCurve, ws, state, furnaceNow, isOnline,
} from '../state.js';
import { Allowed, isActive } from '../types/state.js';
import type { FurnaceState } from '../types/state.js';
import { formatTimeLabel, getErrorMessage } from '../utils.js';
import { say } from '../equipment.js';
import { formatTick, getTempTicks, getUnit, onUnitChange } from '../units.js';
import { addPoint, createChartData, fromHistory, fromState, hasRun } from './data.js';
import { Timeline } from './plan.js';
import { refreshJump, setupChartPicking } from './jump.js';
import {
  encodeHistoryRequest,
  sendRequest,
  DecodedHistoryPoint,
  DecodedHistoryResponse,
} from '../flatbuffers.js';

declare const uPlot: typeof import('../types/uplot');

const COLORS = { furnace: '#ff8a68', catchingUp: '#cfa0ff', plan: '#6fd0ee', case: '#b9b4b0', now: '#fbbf24', text: '#b9b4b0', grid: '#2d2d3a' };
/** Height of the power strip, compared with the temperatures above it */
const STRIP = 0.22;
/** A longer time between points means that nothing was recorded */
const MAX_GAP = 180;
const HOUR = 3600;

/** Set once the user zooms, until Reset Zoom */
let isZoomed = false;
let timeline: Timeline | null = null;

/** The furnace's time in seconds */
export function getNowSeconds(): number {
  return (furnaceNow ?? Date.now()) / 1000;
}

/** Null unless a profile is loaded in Profile mode */
export function getTimeline(): Timeline | null {
  return timeline;
}

function updateTimeline() {
  timeline = profileCurve && state.mode === 2
    ? new Timeline(profileCurve, chartData, { place: state.place_s || 0, hasRun: hasRun(state) }, getNowSeconds())
    : null;
}

function pixelRatio(): number {
  return window.devicePixelRatio || 1;
}

// Under the lines
function drawBackground(u: any) {
  const { ctx, bbox } = u;
  const x = (time: number) => u.valToPos(time, 'x', true);
  const r = pixelRatio();
  const bottom = bbox.top + bbox.height;
  const zero = u.valToPos(Math.max(u.scales.y.min, getLowest()), 'y', true);
  const height = Math.max(0, bottom - zero - 8 * r);

  ctx.save();
  ctx.beginPath();
  ctx.rect(bbox.left, bbox.top, bbox.width, bbox.height);
  ctx.clip();
  const { timestamps, waiting, powers } = chartData;
  for (let i = 1; i < timestamps.length; i++) {
    if (timestamps[i] < u.scales.x.min || timestamps[i - 1] > u.scales.x.max || timestamps[i] - timestamps[i - 1] > MAX_GAP) continue;
    const left = x(timestamps[i - 1]);
    const width = Math.max(1, x(timestamps[i]) - left);
    if (waiting[i]) {
      ctx.fillStyle = 'rgba(207, 160, 255, 0.16)';
      ctx.fillRect(left, bbox.top, width, zero - bbox.top);
    }
    ctx.fillStyle = 'rgba(255, 138, 104, 0.45)';
    ctx.fillRect(left, bottom - height * powers[i] / 100, width, height * powers[i] / 100);
  }
  ctx.strokeStyle = COLORS.grid;
  ctx.lineWidth = r;
  ctx.strokeRect(bbox.left, bottom - height, bbox.width, height);
  ctx.restore();

  ctx.save();
  ctx.fillStyle = COLORS.text;
  ctx.font = `${12 * r}px Inter, sans-serif`;
  ctx.textAlign = 'right';
  ctx.fillText('Power', bbox.left - 6 * r, bottom - height / 2 + 4 * r);
  ctx.textAlign = 'left';
  ctx.fillText('100%', bbox.left + bbox.width + 6 * r, bottom - height + 9 * r);
  ctx.font = `600 ${12 * r}px Inter, sans-serif`;
  ctx.fillText(`${say('Furnace')} °${getUnit()}`, 2 * r, 12 * r);
  ctx.textAlign = 'right';
  ctx.fillText(`Case °${getUnit()}`, ctx.canvas.width - 2 * r, 12 * r);
  ctx.restore();
}

function drawNow(u: any) {
  const now = getNowSeconds();
  if (now < u.scales.x.min || now > u.scales.x.max) return;
  const { ctx, bbox } = u;
  const r = pixelRatio();
  const x = u.valToPos(now, 'x', true);
  const isStart = timeline !== null && !isActive(state) && state.profile_state !== 4;

  ctx.save();
  ctx.strokeStyle = COLORS.now;
  ctx.fillStyle = COLORS.now;
  ctx.lineWidth = r;
  ctx.setLineDash([4 * r, 4 * r]);
  ctx.beginPath();
  ctx.moveTo(x, bbox.top);
  ctx.lineTo(x, bbox.top + bbox.height);
  ctx.stroke();
  ctx.font = `600 ${12 * r}px Inter, sans-serif`;
  const isNearEnd = x > bbox.left + bbox.width * 0.75;
  ctx.textAlign = isNearEnd ? 'right' : x < bbox.left + bbox.width * 0.25 ? 'left' : 'center';
  ctx.fillText(isStart ? 'Start point' : 'Now', x, bbox.top - 5 * r);
  ctx.restore();

  const temp = chartData.kilnTemps[chartData.kilnTemps.length - 1];
  if (temp === undefined || !u.series[1].show) return;
  ctx.save();
  ctx.fillStyle = COLORS.furnace;
  ctx.beginPath();
  ctx.arc(x, u.valToPos(temp, 'y', true), 5 * r, 0, 2 * Math.PI);
  ctx.fill();
  ctx.restore();
}

/** The bottom of the temperature scale. The power strip is below it */
function getLowest(): number {
  return Math.min(0, Math.floor(Math.min(0, ...chartData.kilnTemps.slice(-1), lowestVisible) / 10) * 10);
}
let lowestVisible = 0;

function getTempRange(_u: unknown, dataMin: number | null, dataMax: number | null): [number, number] {
  lowestVisible = dataMin ?? 0;
  const highest = Math.max(50, dataMax ?? 0) * 1.05;
  const step = highest > 500 ? 100 : highest > 100 ? 50 : 10;
  const top = Math.ceil(highest / step) * step;
  const low = getLowest();
  return [low - (top - low) * STRIP, top];
}

/** Up to double the highest reading, so the line stays in the lower half, away from the furnace's */
function getCaseRange(): [number, number] {
  let highest = 10;
  for (const temp of chartData.caseTemps) if (temp > highest) highest = temp;
  const top = 2 * Math.ceil(highest);
  return [-top * STRIP, top];
}

/** None in the power strip */
function getTicks(lowest: () => number) {
  return (_u: unknown, _axis: number, _min: number, max: number, step: number) => getTempTicks(lowest(), max, step);
}

function getSeriesData(): (number | null | undefined)[][] {
  const { timestamps, kilnTemps, targets, caseTemps, waiting } = chartData;
  const line = timeline?.getLine() ?? [];
  if (!timeline && state.mode === 3 && state.set_temp > 0) {
    line.push({ time: getNowSeconds(), temp: state.set_temp }, { time: getNowSeconds() + 24 * HOUR, temp: state.set_temp });
  }
  const lineStart = line.length ? line[0].time : Infinity;
  const planned = new Map(line.map(point => [point.time, point.temp]));
  const recorded = new Map(timestamps.map((time, i) => [time, i]));
  const times = [...new Set([...timestamps, ...planned.keys()])].sort((a, b) => a - b);

  // Undefined carries the line on across a time that only the other line has; null breaks it
  const furnace: (number | null | undefined)[] = [];
  const catchingUp: (number | null | undefined)[] = [];
  const plan: (number | null | undefined)[] = [];
  const cases: (number | null | undefined)[] = [];
  for (const time of times) {
    const i = recorded.get(time);
    if (i === undefined) {
      [furnace, catchingUp, cases].forEach(list => list.push(undefined));
    } else {
      furnace.push(kilnTemps[i]);
      cases.push(caseTemps[i]);
      catchingUp.push(waiting[i] || waiting[i + 1] ? kilnTemps[i] : null);
    }
    // Before the profile's line begins, the targets of whatever ran then
    plan.push(planned.get(time) ?? (time < lineStart && i !== undefined ? targets[i] : undefined));
  }
  return [times, furnace, plan, cases, catchingUp];
}

onUnitChange(relabelChart);

export function initChart() {
  if (chart || chartInitializing) return;

  if (typeof uPlot === 'undefined') {
    console.warn('uPlot not loaded');
    return;
  }

  const container = document.getElementById('chartContainer');
  const dashboardView = document.getElementById('view-dashboard');
  if (!container || !dashboardView?.classList.contains('active') || container.clientWidth < 100) return;

  setChartInitializing(true);

  const font = '12px Inter, sans-serif';
  const grid = { stroke: COLORS.grid, width: 1 };
  const ticks = { stroke: COLORS.grid };
  const points = { show: false };
  const opts = {
    width: container.clientWidth,
    height: container.clientHeight,
    padding: [30, null, null, null],
    plugins: [{ hooks: { drawAxes: [drawBackground], draw: [drawNow] } }],
    scales: {
      x: { time: true },
      y: { range: getTempRange },
      case: { range: getCaseRange },
    },
    series: [
      {},
      { label: say('Furnace'), stroke: COLORS.furnace, width: 3, points },
      { label: 'Profile', stroke: COLORS.plan, width: 2.5, dash: [8, 6], points },
      { label: 'Case', stroke: COLORS.case, width: 2, dash: [2, 4], scale: 'case', points },
      { label: 'Catching Up To Profile', stroke: COLORS.catchingUp, width: 4, points },
    ],
    axes: [
      { stroke: COLORS.text, grid, ticks, font, size: 34, values: (_: unknown, vals: number[]) => vals.map(v => formatTimeLabel(v)) },
      { stroke: COLORS.text, grid, ticks, font, size: 50, splits: getTicks(getLowest), values: (_: unknown, vals: number[]) => vals.map(formatTick) },
      { stroke: COLORS.text, grid: { show: false }, ticks, font, size: 44, scale: 'case', side: 1, splits: getTicks(() => 0), values: (_: unknown, vals: number[]) => vals.map(formatTick) },
    ],
    legend: { show: false },
    cursor: { show: true, x: false, y: false, points: { show: false }, drag: { x: true, y: false } },
    hooks: {
      setScale: [
        (_u: unknown, key: string) => {
          if (key !== 'x') return;
          updateOverviewBar();
          refreshJump();
        },
      ],
      setSelect: [
        (u: any) => {
          if (u.select.width <= 0) return;
          stopFollowing();
        },
      ],
    },
  };

  window.setTimeout(() => {
    try {
      container.innerHTML = '';
      updateTimeline();
      const now = getNowSeconds();
      const data = chartData.timestamps.length ? getSeriesData() : [[now - 60, now], [null, null], [null, null], [null, null], [null, null]];
      setChart(new uPlot(opts as any, data, container));
      setChartInitializing(false);

      createChartLegend();
      showDefaultView();

      new ResizeObserver(() => {
        if (chart && container.clientWidth > 0) {
          chart.setSize({ width: container.clientWidth, height: container.clientHeight });
          refreshJump();
        }
      }).observe(container);

      container.addEventListener('wheel', (e: WheelEvent) => {
        if (!chart) return;
        e.preventDefault();

        const rect = chart.root.querySelector('.u-over')!.getBoundingClientRect();
        const { min, max } = chart.scales.x;
        // A trackpad moved sideways, or Shift and the wheel, which some browsers report as vertical
        const sideways = Math.abs(e.deltaX) > Math.abs(e.deltaY) ? e.deltaX : e.shiftKey ? e.deltaY : 0;
        if (sideways !== 0) {
          slideChart(sideways / rect.width);
          return;
        }
        if (e.deltaY === 0) return;
        const cursorPct = Math.min(1, Math.max(0, (e.clientX - rect.left) / rect.width));
        const range = limitRange((max - min) * (e.deltaY > 0 ? 1.2 : 0.8));
        const cursorTime = min + (max - min) * cursorPct;
        stopFollowing();
        chart.setScale('x', { min: cursorTime - range * cursorPct, max: cursorTime + range * (1 - cursorPct) });
      }, { passive: false });

      setupTouchHandlers(container);
      setupChartPicking(container);
      setupOverviewBar();
      updateOverviewBar();
      updateChartData();
    } catch (e) {
      console.error('Failed to initialize chart:', e);
      setChart(null);
      setChartInitializing(false);
    }
  }, 100);
}

function limitRange(range: number): number {
  return Math.max(CHART_MIN_WINDOW, Math.min(getChartMaxRange(), range));
}

/** Once the user picks what to look at, new readings mustn't move it */
function stopFollowing() {
  isZoomed = true;
  setAutoScrollEnabled(false);
  updateAutoScrollButton();
}

function setupTouchHandlers(el: HTMLElement) {
  let touchStartX: number | null = null;
  let touchStartScale: { min: number; max: number } | null = null;
  let initialPinchDistance: number | null = null;
  let isPanning = false;

  el.addEventListener('touchstart', (e: TouchEvent) => {
    if (!chart) return;
    if (e.touches.length === 1) {
      touchStartX = e.touches[0].clientX;
      touchStartScale = { min: chart.scales.x.min, max: chart.scales.x.max };
    } else if (e.touches.length === 2) {
      initialPinchDistance = Math.hypot(
        e.touches[0].clientX - e.touches[1].clientX,
        e.touches[0].clientY - e.touches[1].clientY,
      );
      touchStartScale = { min: chart.scales.x.min, max: chart.scales.x.max };
    }
  }, { passive: true });

  el.addEventListener('touchmove', (e: TouchEvent) => {
    if (!chart || !touchStartScale) return;

    if (e.touches.length === 1 && touchStartX !== null) {
      // A tap picks a point, so ignore the small movements in one
      const dx = e.touches[0].clientX - touchStartX;
      if (!isPanning && Math.abs(dx) < 10) return;
      isPanning = true;
      if (e.cancelable) e.preventDefault();
      stopFollowing();
      const pxPerSec = el.clientWidth / (touchStartScale.max - touchStartScale.min);
      const dt = dx / pxPerSec;
      chart.setScale('x', { min: touchStartScale.min - dt, max: touchStartScale.max - dt });
    } else if (e.touches.length === 2 && initialPinchDistance !== null) {
      if (e.cancelable) e.preventDefault();
      stopFollowing();
      const currentDistance = Math.hypot(
        e.touches[0].clientX - e.touches[1].clientX,
        e.touches[0].clientY - e.touches[1].clientY,
      );
      const scale = initialPinchDistance / currentDistance;
      const range = (touchStartScale.max - touchStartScale.min) * scale;
      const center = (touchStartScale.min + touchStartScale.max) / 2;
      const clampedRange = limitRange(range);
      chart.setScale('x', { min: center - clampedRange / 2, max: center + clampedRange / 2 });
    }
  }, { passive: false });

  const end = () => {
    isPanning = false;
    touchStartX = null;
    touchStartScale = null;
    initialPinchDistance = null;
  };
  el.addEventListener('touchend', end, { passive: true });
  el.addEventListener('touchcancel', end, { passive: true });
}

export async function loadChartHistory() {
  try {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      console.warn('Not connected, cannot load history');
      return;
    }

    // It comes in pages, oldest first
    const points: DecodedHistoryPoint[] = [];
    let hasMore = true;
    while (hasMore) {
      const since = points.length ? points[points.length - 1].t : 0;
      const resp = await sendRequest(ws, encodeHistoryRequest(since)) as DecodedHistoryResponse;
      points.push(...resp.data);
      hasMore = resp.hasMore && resp.data.length > 0;
    }

    Object.assign(chartData, createChartData());
    points.forEach(point => addPoint(chartData, fromHistory(point)));
    updateChartData();
  } catch (err) {
    console.warn('Failed to load chart history:', getErrorMessage(err));
  }
}

export function addChartPoint(newState: FurnaceState) {
  if (Number.isNaN(newState.kiln_temp)) return;
  addPoint(chartData, fromState(newState, getNowSeconds()));
  updateChartData();
}

export function updateChartData() {
  updateTimeline();
  if (!chart) return;

  const { min, max } = chart.scales.x;
  chart.setData(getSeriesData(), false);
  if (!autoScrollEnabled) chart.setScale('x', { min, max });
  else if (isZoomed) follow(max - min);
  else showDefaultView();

  updateLegend();
  updateOverviewBar();
  refreshJump();
}

function follow(range: number) {
  const now = getNowSeconds();
  chart?.setScale('x', { min: now - range * 0.67, max: now + range * 0.33 });
}

/** The whole profile, or the last hour or so without one */
export function showDefaultView() {
  if (!chart) return;
  if (!timeline) {
    follow(HOUR);
    return;
  }
  const now = getNowSeconds();
  const start = timeline.start;
  const end = Math.max(timeline.end, now);
  const range = end - start;
  chart.setScale('x', { min: Math.min(start, now - range * 0.08) - range * 0.02, max: end + range * 0.02 });
}

export function getChartMaxRange(): number {
  const now = getNowSeconds();
  const oldest = chartData.timestamps.length > 0 ? chartData.timestamps[0] : now - HOUR;
  return Math.max(now + 6 * HOUR, getProfileEndTime()) - oldest;
}

export function getProfileEndTime(): number {
  return timeline?.end ?? getNowSeconds();
}

export function resetZoom() {
  isZoomed = false;
  setAutoScrollEnabled(true);
  updateAutoScrollButton();
  showDefaultView();
}

/** Move along at the same zoom, by a fraction of what's in view. Stops at the ends of the history and the profile */
export function slideChart(fraction: number) {
  if (!chart) return;
  const { min, max } = chart.scales.x;
  const now = getNowSeconds();
  const first = Math.min(chartData.timestamps[0] ?? now, timeline?.start ?? now, now - HOUR);
  const last = Math.max(now + HOUR, getProfileEndTime());
  const wanted = (max - min) * fraction;
  const shift = fraction < 0 ? Math.min(0, Math.max(wanted, first - min)) : Math.max(0, Math.min(wanted, last - max));
  if (shift === 0) return;
  stopFollowing();
  chart.setScale('x', { min: min + shift, max: max + shift });
}

export function toggleAutoScroll() {
  if (!chart) return;
  setAutoScrollEnabled(!autoScrollEnabled);
  updateAutoScrollButton();
  updateChartData();
}

export function updateAutoScrollButton() {
  const btn = document.getElementById('autoScrollBtn') as HTMLButtonElement | null;
  if (!btn) return;
  btn.textContent = autoScrollEnabled ? 'Auto Scroll: On' : 'Auto Scroll: Off';
}

/** Whether the furnace accepts a jump now, and there's a line to choose it on */
export function canJump(): boolean {
  return isOnline && timeline !== null && (state.allowed_commands & Allowed.Jump) !== 0;
}

const LEGEND = [
  { series: 1, color: COLORS.furnace, width: 4, dash: '' },
  { series: 2, color: COLORS.plan, width: 2.5, dash: '8 6' },
  { series: 3, color: COLORS.case, width: 2, dash: '2 4' },
  { series: 4, color: COLORS.catchingUp, width: 5, dash: '' },
];

function createChartLegend() {
  const legend = document.getElementById('chartLegend');
  if (!legend || !chart) return;
  legend.innerHTML = LEGEND.map(({ series, color, width, dash }) => `<button class="chart-legend-item" data-series="${series}" aria-pressed="true" title="Show or hide this line">`
    + `<svg width="28" height="8" aria-hidden="true"><path d="M0 4h28" stroke="${color}" stroke-width="${width}" stroke-dasharray="${dash}"/></svg>`
    + `<span>${chart!.series[series].label}</span></button>`).join('');

  legend.querySelectorAll<HTMLElement>('button').forEach(item => {
    item.addEventListener('click', () => {
      if (!chart) return;
      const series = Number(item.dataset.series);
      const isShown = !chart.series[series].show;
      chart.setSeries(series, { show: isShown });
      item.setAttribute('aria-pressed', String(isShown));
    });
  });
  updateLegend();
}

/** After the unit or the equipment's name changes. The lines stay where they are */
export function relabelChart() {
  const name = document.querySelector('#chartLegend [data-series="1"] span');
  if (name) name.textContent = say('Furnace');
  chart?.redraw(false, true);
}

// Only the lines that there are
function updateLegend() {
  const show = (series: number, isShown: boolean) => {
    const item = document.querySelector<HTMLElement>(`#chartLegend [data-series="${series}"]`);
    if (item) item.hidden = !isShown;
    return item;
  };
  const plan = show(2, timeline !== null || chartData.targets.some(target => target !== null))?.querySelector('span');
  if (plan) plan.textContent = timeline ? 'Profile' : 'Target';
  show(4, chartData.waiting.includes(true));
}

function setupOverviewBar() {
  const overview = document.getElementById('chartOverview');
  if (!overview) return;

  const viewport = document.createElement('div');
  viewport.className = 'overview-viewport';
  overview.appendChild(viewport);

  let dragging = false;
  let startX = 0;
  let startLeft = 0;

  viewport.addEventListener('mousedown', (e: MouseEvent) => {
    dragging = true;
    stopFollowing();
    startX = e.clientX;
    startLeft = parseFloat(viewport.style.left || '0');
    e.preventDefault();
  });

  document.addEventListener('mousemove', (e: MouseEvent) => {
    if (!dragging || !chart) return;

    const dx = e.clientX - startX;
    const overviewWidth = overview.clientWidth;
    const dPct = (dx / overviewWidth) * 100;

    const now = getNowSeconds();
    const oldest = chartData.timestamps[0] || now - 3600;
    const profileEnd = getProfileEndTime();
    const rightEdge = Math.max(now + 6 * 3600, profileEnd);
    const fullRange = rightEdge - oldest;

    const viewRange = chart.scales.x.max - chart.scales.x.min;
    const newLeftPct = Math.max(0, Math.min(100 - (viewRange / fullRange * 100), startLeft + dPct));
    const newMin = oldest + (newLeftPct / 100) * fullRange;
    const newMax = newMin + viewRange;

    chart.setScale('x', { min: newMin, max: newMax });
  });

  document.addEventListener('mouseup', () => {
    dragging = false;
  });

  overview.addEventListener('click', (e: MouseEvent) => {
    if (!chart) return;
    const target = e.target as HTMLElement;
    if (target.classList.contains('overview-viewport')) return;
    stopFollowing();

    const rect = overview.getBoundingClientRect();
    const clickPct = (e.clientX - rect.left) / rect.width;

    const now = getNowSeconds();
    const oldest = chartData.timestamps[0] || now - 3600;
    const profileEnd = getProfileEndTime();
    const rightEdge = Math.max(now + 6 * 3600, profileEnd);
    const fullRange = rightEdge - oldest;

    const viewRange = chart.scales.x.max - chart.scales.x.min;
    const centerTime = oldest + clickPct * fullRange;
    const newMin = centerTime - viewRange / 2;
    const newMax = centerTime + viewRange / 2;

    chart.setScale('x', { min: newMin, max: newMax });
  });
}

function updateOverviewBar() {
  const overview = document.getElementById('chartOverview');
  if (!overview || !chart) return;

  const viewport = overview.querySelector<HTMLElement>('.overview-viewport');
  if (!viewport) return;

  const now = getNowSeconds();
  const oldest = chartData.timestamps.length > 0 ? chartData.timestamps[0] : now - 3600;
  const profileEnd = getProfileEndTime();
  const rightEdge = Math.max(now + 6 * 3600, profileEnd);
  const fullRange = rightEdge - oldest;

  const viewMin = chart.scales.x.min;
  const viewMax = chart.scales.x.max;

  const leftPct = ((viewMin - oldest) / fullRange) * 100;
  const widthPct = ((viewMax - viewMin) / fullRange) * 100;

  viewport.style.left = `${Math.max(0, leftPct)}%`;
  viewport.style.width = `${Math.min(100 - Math.max(0, leftPct), widthPct)}%`;
}

