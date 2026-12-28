// The power strip under the temperatures, and the shading where the profile waited

import { say } from '../equipment.js';
import { getUnit } from '../units.js';
import { COLORS } from './colors.js';

/** Its height, compared with the temperatures above it */
export const STRIP = 0.22;

export function pixelRatio(): number {
  return window.devicePixelRatio || 1;
}

/** The temperature scale for these temperatures, with room for the strip below it */
export function addStrip(lowest: number, highest: number): [number, number] {
  const wanted = Math.max(50, highest) * 1.05;
  const step = wanted > 500 ? 100 : wanted > 100 ? 50 : 10;
  const top = Math.ceil(wanted / step) * step;
  return [lowest - (top - lowest) * STRIP, top];
}

/**
 * Draw it under the lines, with the title of the temperature axis
 * @param points Each point covers the time since the one before
 * @param maxGap A longer time than this between points means that nothing was recorded
 */
export function drawPower(u: any, points: { timestamps: number[]; waiting: boolean[]; powers: number[] }, lowest: number, maxGap: number) {
  const { ctx, bbox } = u;
  const x = (time: number) => u.valToPos(time, 'x', true);
  const r = pixelRatio();
  const bottom = bbox.top + bbox.height;
  const zero = u.valToPos(Math.max(u.scales.y.min, lowest), 'y', true);
  const height = Math.max(0, bottom - zero - 8 * r);

  ctx.save();
  ctx.beginPath();
  ctx.rect(bbox.left, bbox.top, bbox.width, bbox.height);
  ctx.clip();
  const { timestamps, waiting, powers } = points;
  for (let i = 1; i < timestamps.length; i++) {
    if (timestamps[i] < u.scales.x.min || timestamps[i - 1] > u.scales.x.max || timestamps[i] - timestamps[i - 1] > maxGap) continue;
    const left = x(timestamps[i - 1]);
    const width = Math.max(1, x(timestamps[i]) - left);
    if (waiting[i]) {
      ctx.fillStyle = COLORS.waiting;
      ctx.fillRect(left, bbox.top, width, zero - bbox.top);
    }
    ctx.fillStyle = COLORS.power;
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
  ctx.restore();
}

/** Shade each restart where nobody knows how long the furnace was off, and say so */
export function drawJoins(u: any, timestamps: number[], joins: number[]) {
  const { ctx, bbox } = u;
  const r = pixelRatio();
  for (const time of joins) {
    const before = timestamps[timestamps.findIndex(recorded => recorded >= time) - 1];
    if (before === undefined || time < u.scales.x.min || before > u.scales.x.max) continue;
    const left = Math.max(bbox.left, u.valToPos(before, 'x', true));
    const right = Math.min(bbox.left + bbox.width, u.valToPos(time, 'x', true));
    ctx.save();
    ctx.fillStyle = COLORS.grid;
    ctx.fillRect(left, bbox.top, Math.max(3 * r, right - left), bbox.height);
    ctx.fillStyle = COLORS.text;
    ctx.font = `600 ${12 * r}px Inter, sans-serif`;
    // Upright, because the gap is narrow
    ctx.translate((left + right) / 2, bbox.top + bbox.height / 2);
    ctx.rotate(-Math.PI / 2);
    ctx.textAlign = 'center';
    ctx.fillText('Restarted, time off unknown', 0, 4 * r);
    ctx.restore();
  }
}
