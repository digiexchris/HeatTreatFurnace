import { test, expect } from '@playwright/test';
import { buildCurve } from '../src/utils';
import { buildProfilePreviewData } from '../src/chart/preview';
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
