import type { Page } from '@playwright/test';
import { expect, Operator, scenario, test } from './furnace';

/** Before 2026, so the furnace takes it for a clock that isn't set */
const UNSET = Date.UTC(2020, 0, 1);
const DAY = 86400000;

async function shiftClock(page: Page, ms: number) {
  await page.addInitScript(shift => {
    const Real = Date;
    class Shifted extends Real {
      constructor(...args: unknown[]) {
        super(...(args.length ? args : [Real.now() + shift]) as [number]);
      }
      static now() { return Real.now() + shift; }
    }
    window.Date = Shifted as DateConstructor;
  }, ms);
}

const clockStatus = (operator: Operator) => operator.page.locator('#controllerStatus li', { hasText: 'Clock' }).locator('strong');
const logRow = (operator: Operator, name: string) => operator.page.locator('#logsTableBody tr', { hasText: name });

async function openLog(operator: Operator, name: string) {
  await operator.go('#/logs');
  await logRow(operator, name).getByRole('button', { name: 'View Chart' }).click();
  await expect(operator.text('logDetails')).toBeVisible();
}

/** A log is written when the run stops, or every 5 minutes */
async function runBriefly(operator: Operator) {
  await operator.run();
  await operator.page.click('#stopBtn');
  await expect(operator.badge).toHaveText('Stopped');
}

test(scenario('time', 'The time comes from the internet, or else from a browser'), async ({ operator, browser, sim }) => {
  await operator.open('#/system');
  await expect(clockStatus(operator)).toHaveText('Set by a browser. No internet time');
  await operator.setInternet(true);
  await expect(clockStatus(operator)).toHaveText('Set from the internet');
  await operator.setInternet(false);

  const other = new Operator(await (await browser.newContext()).newPage(), sim);
  await other.open('#/system');
  await expect(clockStatus(other)).toHaveText('Set from the internet');
  await other.page.context().close();
});

test(scenario('time', 'Nothing is lost when the furnace never knows the time'), async ({ operator, sim }) => {
  await shiftClock(operator.page, UNSET - Date.now());
  await operator.open('#/system');
  await expect(clockStatus(operator)).toHaveText('Not set');
  await operator.go('#/');
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.text('dashRunTime')).toHaveText(/^([6-9]|1\d) min$/, { timeout: 20000 });

  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...', { timeout: 15000 });
  await sim.start();
  await operator.expectLive();
  await operator.pressOn();
  await operator.setMode('profile');
  await operator.start();
  await operator.setSpeed(100);
  const before = await operator.text('dashRunTime').innerText();
  await expect(operator.text('dashRunTime')).toHaveText(new RegExp(`^${parseInt(before, 10) + 6} min$`), { timeout: 20000 });
  await operator.page.click('#stopBtn');
  await expect(operator.badge).toHaveText('Stopped');

  await operator.go('#/logs');
  await expect(operator.page.locator('#logsTableBody tr')).toHaveCount(1);
  await expect(logRow(operator, '00001_test-profile.csv')).toContainText('Date unknown');
  await openLog(operator, 'test-profile');
  await expect(operator.text('logWhen')).toHaveText('Date unknown. Times are counted from the start');
  await expect(operator.text('logEvents')).toContainText('0:00Started at step 1');
  await expect(operator.text('logEvents')).toContainText('Restarted, time off unknown');
});

test(scenario('time', 'A browser that connects later dates what was already recorded'), async ({ operator, browser, sim }) => {
  await shiftClock(operator.page, UNSET - Date.now());
  await operator.open();
  await runBriefly(operator);
  await operator.go('#/logs');
  await expect(logRow(operator, 'test-profile')).toContainText('Date unknown');

  const later = new Operator(await (await browser.newContext()).newPage(), sim);
  await later.open('#/logs');
  await expect(logRow(later, 'test-profile')).toContainText(/Today, \d+:\d\d/);
  await openLog(later, 'test-profile');
  await expect(later.text('logWhen')).toHaveText(/^Today, \d+:\d\d [AP]M to \d+:\d\d [AP]M$/);
  await later.page.context().close();
});

test(scenario('time', 'Browsers whose clocks disagree'), async ({ operator, browser, sim }) => {
  await shiftClock(operator.page, DAY);
  await operator.open();
  await operator.run();

  const other = new Operator(await (await browser.newContext()).newPage(), sim);
  await other.open();
  for (const viewer of [operator, other]) {
    // With a date if it isn't today
    await expect(viewer.text('dashEnd')).toHaveText(/^about \d+:\d\d [AP]M$/);
  }
  await operator.page.click('#stopBtn');
  await expect(operator.badge).toHaveText('Stopped');
  for (const viewer of [operator, other]) {
    await openLog(viewer, 'test-profile');
    await expect(viewer.text('logWhen')).toHaveText(/^Today, /);
  }
  await other.page.context().close();
});
