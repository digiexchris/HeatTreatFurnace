import { test, expect } from '@playwright/test';
import { dateCurrent, findDates, forgetClock, getClockSeconds, setClock, toLocal } from '../src/clock';
import { fillTimes, parseLog } from '../src/log';

const HOUR = 3600;
const START = 1800000000;
const zeroAt = (seconds: number) => seconds * 1000;

test.beforeEach(() => forgetClock());

test('dates known for every startup are used as they are', () => {
  setClock(5000 * 1000, 0);
  const startups = [{ start: 600, zeroMs: zeroAt(START) }, { start: 2000, zeroMs: zeroAt(START + HOUR) }];
  expect(findDates([600, 700, 2000, 2100], startups))
    .toEqual({ times: [START + 600, START + 700, START + HOUR + 2000, START + HOUR + 2100], joins: [], areKnown: true });
});

test('an unknown time off is a fixed gap, whichever side has the date', () => {
  setClock(5000 * 1000, 0);
  const unknown = { start: 600, zeroMs: 0 };
  expect(findDates([600, 700, 2000, 2100], [unknown, { start: 2000, zeroMs: zeroAt(START) }]))
    .toEqual({ times: [START + 1600, START + 1700, START + 2000, START + 2100], joins: [2], areKnown: true });
  expect(findDates([600, 700, 2000, 2100], [{ start: 600, zeroMs: zeroAt(START) }, { start: 2000, zeroMs: 0 }]))
    .toEqual({ times: [START + 600, START + 700, START + 1000, START + 1100], joins: [2], areKnown: true });
  expect(findDates([600, 700, 2000, 2100, 4000], [unknown, { start: 2000, zeroMs: 0 }, { start: 4000, zeroMs: 0 }]))
    .toEqual({ times: [0, 100, 400, 500, 800], joins: [2, 4], areKnown: false });
});

test('dates that disagree with the order are not believed', () => {
  setClock(5000 * 1000, 0);
  const startups = [{ start: 600, zeroMs: zeroAt(START + 24 * HOUR) }, { start: 2000, zeroMs: zeroAt(START) }];
  expect(findDates([600, 2000], startups)).toEqual({ times: [START + 1700, START + 2000], joins: [1], areKnown: true });
  expect(findDates([], startups)).toEqual({ times: [], joins: [], areKnown: false });
});

test("the history lines up with now, whatever the furnace's clock says", () => {
  for (const date of [0, Date.now() - 24 * HOUR * 1000]) {
    forgetClock();
    setClock(5000 * 1000, date);
    expect(getClockSeconds()).toBeCloseTo(5000, 3);
    const zeroMs = date ? date - 5000 * 1000 : 0;
    const { times } = findDates([4000, 5000], dateCurrent([{ start: 3000, zeroMs }]));
    expect(Math.abs(times[1] - Date.now() / 1000)).toBeLessThan(2);
    expect(times[1] - times[0]).toBeCloseTo(1000, 3);
    if (date) expect(Math.abs(toLocal(date) - Date.now())).toBeLessThan(2000);
  }
});

const HEADER = 'time,clock_s,event,segment,target_c,kiln_c,case_c,power_pct,average_a,kwh,place_s,waiting,firmware';
const line = (time: string, clock: number, event: string) => `${time},${clock},${event},1,20,20,20,0,0,,0,0,`;

test('a downloaded log has every time that can be worked out', () => {
  setClock(5000 * 1000, 0);
  const text = [HEADER, line('', 600, 'start'), line('', 660, ''), 'cut o', ''].join('\n');
  const zeroMs = Date.UTC(2026, 5, 1, 12) - 600 * 1000;
  expect(fillTimes(text, [{ start: 600, zeroMs }]).split('\n').slice(1))
    .toEqual([line('2026-06-01T12:00:00Z', 600, 'start'), line('2026-06-01T12:01:00Z', 660, ''), 'cut o', '']);
  expect(fillTimes(text, [{ start: 600, zeroMs: 0 }])).toBe(text);
  expect(parseLog(text, []).isDated).toBe(false);
  // Once the furnace has forgotten that startup, the rows' own times are used
  const own = [HEADER, line('', 600, 'start'), line('2026-06-01T12:01:00Z', 660, '')].join('\n');
  expect(parseLog(own, []).rows.map(row => row.time)).toEqual([Date.UTC(2026, 5, 1, 12) / 1000, Date.UTC(2026, 5, 1, 12, 1) / 1000]);
});
