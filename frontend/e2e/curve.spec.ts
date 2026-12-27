import { test, expect } from '@playwright/test';
import { buildCurve } from '../src/utils';
import { buildProfilePreviewData } from '../src/chart/preview';
import { describeJump, findPasses, getTempAt, Timeline } from '../src/chart/plan';
import { addPoint, createChartData, MAX_POINTS } from '../src/chart/data';
import type { ChartPoint } from '../src/chart/data';
const t = (hours: number, minutes: number) => ({ hours, minutes, seconds: 0 });
test('curve', () => {
  expect(buildCurve([{ target: 800, ramp_time: t(0, 40), dwell_time: t(0, 20) }, { target: 850, ramp_time: t(0, 10), dwell_time: t(0, 30) }], 20))
    .toEqual({ minutes: [0, 40, 60, 70, 100], temps: [20, 800, 800, 850, 850] });
  expect(buildCurve([{ target: 100, ramp_time: t(0, 0), dwell_time: t(0, 5) }], 20)).toEqual({ minutes: [0, 0, 5], temps: [20, 100, 100] });
  expect(buildCurve([{ target: 20, ramp_time: t(0, 0), dwell_time: t(0, 5) }], 20)).toEqual({ minutes: [0, 5], temps: [20, 20] });
});

test("a preview starts at the profile's own start temperature", () => {
  const segments = [{ target: 800, ramp_time: t(0, 40), dwell_time: t(0, 20) }];
  expect(buildProfilePreviewData(JSON.stringify({ start_temp: 150, segments }))).toEqual([[0, 40, 60], [150, 800, 800]]);
  expect(buildProfilePreviewData(JSON.stringify({ segments }))).toEqual([[0, 40, 60], [20, 800, 800]]);
});

/** Two peaks: 20 to 800 in 40 min, 20 min there, down to 300 in 10 min, 30 min there, up to 600 at once, 10 min there */
const TWO_PEAKS = [[800, 40, 20], [300, 10, 30], [600, 0, 10]] as const;
const { minutes: times, temps } = buildCurve(TWO_PEAKS.map(([target, ramp, dwell]) => ({ target, ramp_time: t(0, ramp), dwell_time: t(0, dwell) })), 20);
const curve = {
  name: 'two-peaks.json', times, temps, durationMinutes: 110,
  segments: TWO_PEAKS.map(([target, ramp, dwell]) => ({ target, ramp: ramp * 60, dwell: dwell * 60 })),
};
const point = (time: number, place: number | null, more: Partial<ChartPoint> = {}): ChartPoint =>
  ({ time, kiln: 100, target: 100, case: 25, power: 50, place, isWaiting: false, isLidOpen: false, ...more });
/** Points every 30 s, from places */
const record = (start: number, places: (number | null)[]) => {
  const data = createChartData();
  places.forEach((place, i) => addPoint(data, point(start + i * 30, place)));
  return data;
};
const range = (from: number, count: number) => Array.from({ length: count }, (_, i) => from + i * 30);

test('the planned temperature, and every time the profile passes one', () => {
  expect(getTempAt(curve, 0)).toBe(20);
  expect(getTempAt(curve, 20 * 60)).toBe(410);
  expect(getTempAt(curve, 100 * 60)).toBe(600);
  expect(getTempAt(curve, 110 * 60)).toBe(600);
  expect(findPasses(curve, 410)).toEqual([{ place: 1200, isHeating: true }, { place: 4068, isHeating: false }, { place: 6000, isHeating: true }]);
  expect(findPasses(curve, 800)).toEqual([{ place: 2400, isHeating: true }, { place: 3600, isHeating: false }]);
  expect(findPasses(curve, 900)).toEqual([]);
});

test('before a run, the profile starts from now, and a chosen start point is at now', () => {
  const data = record(0, Array(10).fill(null));
  expect(new Timeline(curve, data, { place: 0, hasRun: false }, 1000).start).toBe(1000);
  const moved = new Timeline(curve, data, { place: 1200, hasRun: false }, 1000);
  expect(moved.start).toBe(-200);
  expect(moved.end).toBe(1000 + 6600 - 1200);
  expect(moved.getPlace(1000)).toBe(1200);
  expect(moved.getPlace(-201)).toBeNull();
  expect(moved.getPlace(moved.end)).toBeNull();
});

test('the planned line is stretched where the run waited, and the rest moves later', () => {
  // 5 minutes of progress, 10 minutes of waiting, then 5 more of progress
  const places = [null, null, ...range(0, 11), ...Array(20).fill(300), ...range(330, 10)];
  const data = record(0, places);
  const timeline = new Timeline(curve, data, { place: 610, hasRun: true }, places.length * 30 - 20);
  expect(timeline.start).toBe(60);
  expect(timeline.getTime(150)).toBe(210);
  expect(timeline.end).toBe(60 + 6600 + 600);
  expect(timeline.getPlace(60 + 300 + 300)).toBe(300);
  const line = timeline.getLine();
  expect(line.filter(({ time }) => time >= 360 && time <= 960).every(({ temp }) => temp === getTempAt(curve, 300))).toBe(true);
  expect(line.every(({ time }, i) => i === 0 || time > line[i - 1].time)).toBe(true);
  expect(line[line.length - 1].temp).toBe(600);
});

test('a jump starts the line again from the new place', () => {
  const data = record(0, [...range(0, 10), ...range(3000, 10)]);
  const timeline = new Timeline(curve, data, { place: 3300, hasRun: true }, 600);
  expect(timeline.getTime(3000)).toBe(300);
  expect(timeline.start).toBe(300 - 3000);
  const back = new Timeline(curve, record(0, [...range(3000, 10), ...range(60, 10)]), { place: 360, hasRun: true }, 600);
  expect(back.getTime(60)).toBe(300);
});

test('what a jump means', () => {
  expect(describeJump(curve, 3300, 0, 100)).toEqual({ heatBy: 700, notes: ['Skips 15 min of the dwell at 800.0°C.', '55 min of the profile left.'] });
  expect(describeJump(curve, 0, 1200, 500)).toEqual({ heatBy: 0, notes: ['The furnace cools down by 480°C first, with the heat off. This can take hours.', 'Repeats 20 min.', '1 h 50 min of the profile left.'] });
  expect(describeJump(curve, 1200, 1200, 400)).toEqual({ heatBy: 0, notes: ['1 h 30 min of the profile left.'] });
});

test('live readings never push out the last 24 hours, and changes are kept', () => {
  const data = createChartData();
  const DAY = 24 * 3600;
  for (let time = 0; time < DAY + 3600; time += 0.5) addPoint(data, point(time, null));
  expect(data.timestamps.length).toBeLessThanOrEqual(MAX_POINTS);
  expect(data.timestamps[data.timestamps.length - 1] - data.timestamps[0]).toBeGreaterThan(DAY - 60);
  expect(new Set(Object.values(data).map(list => list.length)).size).toBe(1);

  const run = createChartData();
  [point(0, 0), point(0.5, 0), point(1, 1, { isWaiting: true }), point(1.5, 1), point(2, 2), point(2.5, 2)].forEach(p => addPoint(run, p));
  expect(run.waiting).toContain(true);
  addPoint(run, point(2.2, 2));
  expect(run.timestamps[run.timestamps.length - 1]).toBe(2.5);
});
