// The chart of one run log

import { say } from '../equipment.js';
import { formatTick, getTempTicks, onUnitChange } from '../units.js';
import type { LogEvent, LogRow } from '../log.js';
import { COLORS, onColorChange } from './colors.js';
import { addStrip, drawJoins, drawPower, pixelRatio } from './strip.js';

declare const uPlot: typeof import('../types/uplot');

let chart: any = null;
let observer: ResizeObserver | null = null;

onUnitChange(() => chart?.redraw(false, true));
onColorChange(() => chart?.redraw(false, false));

export function removeLogChart() {
  observer?.disconnect();
  chart?.destroy();
  chart = null;
}

// A dotted line for each event, with its number in the list above the chart
function drawEvents(u: any, events: LogEvent[]) {
  const { ctx, bbox } = u;
  const r = pixelRatio();
  const radius = 10 * r;
  const right = bbox.left + bbox.width - radius;
  let lastX = -Infinity;
  ctx.save();
  ctx.textAlign = 'center';
  ctx.font = `700 ${12 * r}px Inter, sans-serif`;
  events.forEach((event, i) => {
    const x = u.valToPos(event.time, 'x', true);
    ctx.strokeStyle = COLORS.text;
    ctx.lineWidth = r;
    ctx.setLineDash([2 * r, 4 * r]);
    ctx.beginPath();
    ctx.moveTo(x, bbox.top);
    ctx.lineTo(x, bbox.top + bbox.height);
    ctx.stroke();
    // Side by side if they're close together. Those that don't fit are only in the list
    const left = events.length - 1 - i;
    const place = Math.min(Math.max(x, lastX + 2.1 * radius, bbox.left + radius), right - Math.min(left, 3) * 2.1 * radius);
    if (place < lastX + 2 * radius) return;
    lastX = place;
    ctx.setLineDash([]);
    ctx.fillStyle = COLORS.label;
    ctx.beginPath();
    ctx.arc(place, bbox.top - 14 * r, radius, 0, 2 * Math.PI);
    ctx.fill();
    ctx.fillStyle = COLORS.onLabel;
    ctx.fillText(String(i + 1), place, bbox.top - 9.5 * r);
  });
  ctx.restore();
}

type Line = (number | null)[];

/** Break the lines just before each of these times */
function breakAt(joins: number[], [times, ...lines]: [number[], ...Line[]]): Line[] {
  const at = (time: number) => times.findIndex(recorded => recorded >= time);
  return [times, ...lines].map((line, i) => line.flatMap((value, j) => {
    const join = joins.find(time => at(time) === j);
    return join === undefined ? [value] : [i === 0 ? join - 1 : null, value];
  }));
}

/** @param joins Times of the first row after a restart, if how long the furnace was off isn't known */
export function drawLogChart(container: HTMLElement, rows: LogRow[], events: LogEvent[], joins: number[], formatTime: (time: number) => string) {
  removeLogChart();
  if (typeof uPlot === 'undefined') return;
  const times = rows.map(row => row.time);
  // Nothing was recorded before a row that starts again after a stop
  const isBreak = (row: LogRow) => row.event === 'resume';
  const strip = {
    timestamps: times,
    waiting: rows.map(row => row.isWaiting && !isBreak(row)),
    powers: rows.map(row => isBreak(row) ? 0 : row.power),
  };
  const temps = rows.map(row => Number.isFinite(row.temp) ? row.temp : null);
  const targets = rows.map(row => Number.isFinite(row.target) ? row.target : null);
  const catchingUp = temps.map((temp, i) => strip.waiting[i] || strip.waiting[i + 1] ? temp : null);
  let lowest = 0;
  for (const temp of temps) lowest = Math.min(lowest, Math.floor((temp ?? 0) / 10) * 10);

  const font = '12px Inter, sans-serif';
  const grid = { stroke: () => COLORS.grid, width: 1 };
  const ticks = { stroke: () => COLORS.grid };
  const points = { show: false };
  const start = times[0];
  const end = Math.max(times[times.length - 1], start + 60);
  chart = new uPlot({
    width: container.clientWidth,
    height: container.clientHeight,
    padding: [50, 44, null, null],
    plugins: [{ hooks: { drawAxes: [(u: any) => { drawPower(u, strip, lowest, Infinity); drawJoins(u, times, joins); drawEvents(u, events); }] } }],
    scales: { x: { time: true, range: () => [start, end] }, y: { range: (_u: unknown, _min: number, max: number) => addStrip(lowest, max) } },
    series: [
      {},
      { label: say('Furnace'), stroke: () => COLORS.furnace, width: 3, points },
      { label: 'Profile', stroke: () => COLORS.plan, width: 2.5, dash: [8, 6], points },
      { label: 'Catching Up To Profile', stroke: () => COLORS.catchingUp, width: 4, points },
    ],
    axes: [
      { stroke: () => COLORS.text, grid, ticks, font, size: 34, space: 80, values: (_: unknown, vals: number[]) => vals.map(formatTime) },
      {
        stroke: () => COLORS.text, grid, ticks, font, size: 50,
        splits: (_u: unknown, _axis: number, _min: number, max: number, step: number) => getTempTicks(lowest, max, step),
        values: (_: unknown, vals: number[]) => vals.map(formatTick),
      },
    ],
    legend: { show: false },
    cursor: { show: false },
  } as any, breakAt(joins, [times, temps, targets, catchingUp]), container);

  observer = new ResizeObserver(() => {
    if (chart && container.clientWidth > 0) chart.setSize({ width: container.clientWidth, height: container.clientHeight });
  });
  observer.observe(container);
}
