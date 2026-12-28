import { expect, scenario, test } from './furnace';
import type { Operator } from './furnace';

const SENSOR = 'Furnace thermocouple failed';

test(scenario('dashboard', 'Status bar displays current state'), async ({ operator }) => {
  await operator.open();
  await expect(operator.text('statusTargetGroup')).toBeHidden();
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('dashCase')).toHaveText(/^\d+\.\d°C$/);
  await expect(operator.badge).toHaveText('Off');
});

test(scenario('dashboard', 'Temperature chart displays history'), async ({ operator }) => {
  await operator.open();
  await expect(operator.page.locator('#chartContainer canvas')).toBeVisible();
  const legend = operator.text('chartLegend').locator('button:visible');
  await expect(legend).toHaveText(['Furnace', 'Case']);
  await operator.load();
  await expect(legend).toHaveText(['Furnace', 'Profile', 'Case']);
});

/** A point on the chart: 0 is its left edge, 1 its right */
async function pointOnChart(operator: Operator, x: number, y = 0.5) {
  const box = await operator.page.locator('#chartContainer .u-over').boundingBox();
  if (!box) throw new Error('No chart');
  return { x: box.x + box.width * x, y: box.y + box.height * y };
}

test(scenario('dashboard', 'The history stays on the chart in every mode'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(100);
  await expect.poll(() => operator.number('statusKiln')).toBeGreaterThan(40);
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  const profile = operator.text('chartLegend').getByText('Profile', { exact: true });
  await expect(profile).toBeVisible();
  for (const mode of ['off', 'manual'] as const) {
    await operator.setMode(mode);
    await expect(profile).toBeHidden();
    const { x, y } = await pointOnChart(operator, 0.66);
    await operator.page.mouse.move(x, y);
    await expect(operator.text('chartTip')).toContainText(/Furnace \d+\.\d°C/);
    await expect(operator.text('chartTip')).not.toContainText('profile');
  }
});

test(scenario('dashboard', 'A tooltip follows the mouse on the chart'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  const tip = operator.text('chartTip');
  const at = async (x: number) => { const point = await pointOnChart(operator, x); await operator.page.mouse.move(point.x, point.y); };
  await at(0.5);
  await expect(tip).toContainText(/\d+:\d\d [AP]M\d+ min into the profileProfile \d+\.\d°CClick for options/);
  const first = await tip.innerText();
  await at(0.9);
  await expect(tip).not.toHaveText(first);
  await operator.page.mouse.down();
  await operator.page.mouse.up();
  await expect(operator.text('jumpMenu')).toBeVisible();
  await operator.page.waitForTimeout(550);
  await operator.text('jumpCancelBtn').click();
  await at(0.4);
  await expect(tip).toBeVisible();
  await expect(tip).toContainText('into the profile');
});

test(scenario('dashboard', 'The chart shows where the furnace was catching up'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  const band = operator.text('chartLegend').getByText('Catching Up To Profile');
  await expect(band).toBeHidden();
  await operator.text('jumpOpenBtn').click();
  await operator.text('jumpTemp').fill('200');
  await operator.text('jumpPasses').getByRole('button').first().click();
  await operator.page.waitForTimeout(550);
  await operator.text('jumpBtn').click();
  await expect(operator.hint).toContainText('Waiting for the');
  await expect(band).toBeVisible();
  // It comes from the history after a reload
  await operator.setSpeed(100);
  await operator.page.waitForTimeout(2000);
  await operator.page.reload();
  await operator.expectLive();
  await expect(band).toBeVisible();
});

/** Minutes since midnight at a point on the chart, from the tooltip */
async function timeOnChart(operator: Operator, x: number) {
  const point = await pointOnChart(operator, x);
  await operator.page.mouse.move(point.x, point.y);
  const [, hours, minutes, half] = (await operator.text('chartTip').locator('b').innerText()).match(/^(\d+):(\d+) ([AP]M)$/)!;
  return Number(hours) % 12 * 60 + Number(minutes) + (half === 'PM' ? 720 : 0);
}
const minutesBetween = (from: number, to: number) => (to - from + 1440) % 1440;
/** Either way round, even across midnight */
const minutesApart = (a: number, b: number) => Math.min(minutesBetween(a, b), minutesBetween(b, a));

test(scenario('dashboard', 'Chart zoom controls'), async ({ operator }) => {
  await operator.open();
  await operator.load('hardening.json');
  await expect(operator.text('startPlace')).toBeVisible();
  const whole = minutesBetween(await timeOnChart(operator, 0.02), await timeOnChart(operator, 0.98));
  const pointed = await timeOnChart(operator, 0.2);
  for (let i = 0; i < 4; i++) await operator.page.mouse.wheel(0, -100);
  // Long enough for new readings, which mustn't move it
  await operator.page.waitForTimeout(1500);
  expect(minutesApart(await timeOnChart(operator, 0.2), pointed)).toBeLessThanOrEqual(2);
  expect(minutesBetween(await timeOnChart(operator, 0.02), await timeOnChart(operator, 0.98))).toBeLessThan(whole * 0.6);

  for (let i = 0; i < 8; i++) await operator.page.mouse.wheel(0, 100);
  await operator.page.waitForTimeout(700);
  expect(minutesBetween(await timeOnChart(operator, 0.02), await timeOnChart(operator, 0.98))).toBeGreaterThan(whole * 1.2);

  await operator.button('Reset Zoom').click();
  const [left, right] = [await timeOnChart(operator, 0.3), await timeOnChart(operator, 0.8)];
  const [from, to] = [await pointOnChart(operator, 0.3), await pointOnChart(operator, 0.8)];
  await operator.page.mouse.move(from.x, from.y);
  await operator.page.mouse.down();
  await operator.page.mouse.move(to.x, to.y, { steps: 5 });
  await operator.page.mouse.up();
  await operator.page.waitForTimeout(1500);
  await expect(operator.text('jumpMenu')).toBeHidden();
  expect(minutesApart(await timeOnChart(operator, 0.02), left)).toBeLessThanOrEqual(3);
  expect(minutesApart(await timeOnChart(operator, 0.98), right)).toBeLessThanOrEqual(3);
});

test(scenario('dashboard', 'Move along the chart at the same zoom'), async ({ operator }) => {
  await operator.open();
  await operator.load('hardening.json');
  await expect(operator.text('startPlace')).toBeVisible();
  await timeOnChart(operator, 0.5);
  for (let i = 0; i < 4; i++) await operator.page.mouse.wheel(0, -100);
  const view = async () => [await timeOnChart(operator, 0.02), await timeOnChart(operator, 0.98)];
  const width = ([from, to]: number[]) => minutesBetween(from, to);
  const before = await view();
  const later = operator.page.getByRole('button', { name: 'Move the chart later' });
  const earlier = operator.page.getByRole('button', { name: 'Move the chart earlier' });
  const expectMoved = async (minutes: number) => {
    await operator.page.waitForTimeout(700);
    const after = await view();
    expect(Math.abs(width(after) - width(before))).toBeLessThanOrEqual(2);
    expect(Math.abs((after[0] - before[0] + 2160) % 1440 - 720 - minutes)).toBeLessThanOrEqual(3);
  };
  await earlier.click();
  await expectMoved(-Math.round(width(before) / 0.96 / 2));
  await later.click();
  await expectMoved(0);

  const box = await operator.page.locator('#chartContainer .u-over').boundingBox();
  await timeOnChart(operator, 0.5);
  await operator.page.mouse.wheel(-box!.width / 4, 0);
  await expectMoved(-Math.round(width(before) / 0.96 / 4));
  await timeOnChart(operator, 0.5);
  await operator.page.keyboard.down('Shift');
  await operator.page.mouse.wheel(0, box!.width / 4);
  await operator.page.keyboard.up('Shift');
  await expectMoved(0);

  for (let i = 0; i < 20; i++) await later.click();
  const end = await view();
  expect(width(end)).toBeGreaterThan(width(before) - 3);
  await later.click();
  // The end moves on with the time, so a minute may have passed
  const still = await view();
  still.forEach((minute, i) => expect(minutesBetween(end[i], minute)).toBeLessThanOrEqual(1));
});

test(scenario('dashboard', 'The start point is shown beside Start'), async ({ operator }) => {
  await operator.open();
  await expect(operator.text('startPoint')).toBeHidden();
  await operator.load();
  await expect(operator.text('startPlace')).toHaveText('Starts at the beginning: step 1, heating to 100.0°C');
  await expect(operator.text('startNotes')).toHaveText('18 min of the profile left.');
  await operator.pressOn();
  await operator.start();
  await expect(operator.text('startPlace')).toBeHidden();
  await operator.setSpeed(20);
  await expect.poll(() => operator.text('dashPlace').innerText()).toMatch(/^[2-4] min/);
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.text('startPlace')).toHaveText(/^Starts where it stopped, \d min in: step 1/);
});

test(scenario('dashboard', 'Choose a start point on the chart'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  const { x, y } = await pointOnChart(operator, 0.7, 0.8);
  await operator.page.mouse.click(x, y);
  const menu = operator.text('jumpMenu');
  await expect(menu).toBeVisible();
  const under = await operator.page.evaluate(([px, py]) => document.elementFromPoint(px, py)?.id, [x, y]);
  expect(under).toBe('jumpCancelBtn');
  await expect(operator.text('jumpHeatText')).toContainText('at full power');
  await expect(operator.text('jumpNotes')).toContainText('of the profile left');
  // The second click of a double-click
  await operator.page.mouse.click(x, y);
  await expect(menu).toBeVisible();
  await operator.page.waitForTimeout(550);
  await operator.page.mouse.click(x, y);
  await expect(menu).toBeHidden();
  await expect(operator.text('startPlace')).toContainText('the beginning');

  await operator.page.mouse.click(x, y, { button: 'right' });
  const place = (await operator.text('jumpTitle').innerText()).split(' in')[0];
  await operator.page.waitForTimeout(550);
  await operator.text('jumpBtn').click();
  await expect(menu).toBeHidden();
  await expect(operator.text('startPlace')).toContainText(`Starts ${place} in`);
  await expect(operator.badge).toHaveText('Ready');
  await expect(operator.text('dashHeat')).toHaveText('0%');
});

test(scenario('dashboard', 'Jump during a run'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  const { x, y } = await pointOnChart(operator, 0.85, 0.8);
  await operator.page.mouse.click(x, y);
  await operator.page.waitForTimeout(550);
  await operator.text('jumpBtn').click();
  await expect(operator.text('dashStep')).toHaveText('2 of 2');
  await expect(operator.badge).toHaveText('Running');
});

test(scenario('dashboard', 'Choose a start point from a list'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(20);
  await expect.poll(() => operator.text('dashPlace').innerText()).toMatch(/^[2-4] min/);
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await operator.text('jumpOpenBtn').click();
  const passes = operator.text('jumpPasses');
  await operator.text('jumpTemp').fill('150');
  await expect(passes.getByRole('button')).toHaveText(['11 min in, while heating']);
  await operator.text('jumpTemp').fill('999');
  await expect(passes).toHaveText('The profile never reaches this temperature.');
  const jump = async (button: string) => {
    await operator.text(button).click();
    await expect(operator.text('jumpMenu')).toBeVisible();
    await expect(operator.text('jumpMenu')).toBeInViewport({ ratio: 0.99 });
    await operator.page.waitForTimeout(550);
    await operator.text('jumpBtn').click();
  };
  await jump('jumpBeginning');
  await expect(operator.text('startPlace')).toContainText('Starts at the beginning');
  await jump('jumpStopped');
  await expect(operator.text('startPlace')).toContainText('Starts where it stopped');
});

test(scenario('dashboard', 'Choose a start point with the keyboard'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await operator.text('chartContainer').focus();
  for (let i = 0; i < 3; i++) await operator.page.keyboard.press('ArrowRight');
  await expect(operator.text('chartTip')).toContainText('3 min into the profile');
  await operator.page.keyboard.press('ArrowRight');
  await operator.page.keyboard.press('ArrowRight');
  await expect(operator.text('chartTip')).toContainText('Profile 100.0°C');
  await operator.page.keyboard.press('Enter');
  await expect(operator.text('jumpTitle')).toHaveText('5 min in, 100.0°C');
  await expect(operator.text('jumpCancelBtn')).toBeFocused();
  await operator.page.keyboard.press('Escape');
  await expect(operator.text('jumpMenu')).toBeHidden();
  await expect(operator.text('chartContainer')).toBeFocused();
});

test(scenario('dashboard', 'Fault banner shows what went wrong'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await expect.poll(async () => parseFloat(await operator.text('dashHeat').innerText())).toBeGreaterThan(0);
  await operator.setFault(SENSOR, true);
  await expect(operator.badge).toHaveText(/^Fault \d{3}$/);
  await expect(operator.faultBanner).toBeVisible();
  await expect(operator.text('errorMessage')).toHaveText(/\d{3}/);
  await expect(operator.faultBanner).toContainText('Press ON at the furnace');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('dashCurrent')).toHaveText('0.0 A');
});

test(scenario('dashboard', 'Fault banner persists on page reload'), async ({ operator }) => {
  await operator.open();
  await operator.setFault(SENSOR, true);
  await expect(operator.faultBanner).toBeVisible();
  const message = await operator.text('errorMessage').innerText();
  await operator.page.reload();
  await expect(operator.faultBanner).toBeVisible();
  await expect(operator.text('errorMessage')).toHaveText(message);
});

test(scenario('dashboard', 'A fault is explained on every page'), async ({ operator }) => {
  await operator.open();
  await operator.setFault(SENSOR, true);
  for (const page of ['profiles', 'logs', 'preferences', 'system', 'about']) {
    await operator.go(`#/${page}`);
    await expect(operator.text('errorMessage')).toHaveText(/\d{3}/);
    await expect(operator.text('clearFaultBtn')).toBeVisible();
  }
  await operator.setFault(SENSOR, false);
  await expect(operator.text('clearFaultBtn')).toBeEnabled();
  await operator.text('clearFaultBtn').click();
  await expect(operator.faultBanner).toBeHidden();
});

test(scenario('dashboard', 'Disabled buttons look disabled'), async ({ operator }) => {
  await operator.open();
  for (const id of ['startBtn', 'calibrateBtn', 'tempSetBtn', 'connectBtn', 'clearFaultBtn']) {
    await expect(operator.text(id)).toBeDisabled();
    await expect(operator.text(id)).toHaveCSS('background-color', 'rgb(228, 223, 218)');
  }
});

test(scenario('dashboard', 'Only Clear Fault clears a fault'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await operator.setFault(SENSOR, true);
  await expect(operator.badge).toHaveText(/^Fault \d{3}$/);
  for (const id of ['startBtn', 'sidebarLoadBtn']) await expect(operator.text(id)).toBeDisabled();
  for (const mode of ['off', 'profile', 'manual'] as const) await expect(operator.modeButton(mode)).toBeDisabled();
  await operator.text('stopBtn').click();
  await operator.page.waitForTimeout(700);
  await expect(operator.badge).toHaveText(/^Fault \d{3}$/);
  await operator.text('clearFaultBtn').click();
  await expect(operator.commandError).not.toBeEmpty();
  await expect(operator.badge).toHaveText(/^Fault \d{3}$/);
  await operator.setFault(SENSOR, false);
  await operator.text('clearFaultBtn').click();
  await expect(operator.faultBanner).toBeHidden();
  await expect(operator.badge).toHaveText('Off');
});

test(scenario('dashboard', 'Dashboard shows statistics cards'), async ({ operator }) => {
  await operator.open();
  const titles = operator.page.locator('.cards dt:visible');
  await expect(titles).toHaveText(['Power', 'Case', 'Profile Time', 'Run Time', 'Energy', 'Last Run']);
  await operator.setMode('manual');
  await expect(titles).toHaveText(['Power', 'Case', 'Time Held', 'Energy']);
  await operator.pressOn();
  await operator.hold(200);
  await expect(operator.text('dashHeld')).toHaveText(/^\d+ (s|min)$/);
});

test(scenario('dashboard', 'Power in kW and energy need a line voltage and a calibrated current sensor'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(10);
  await expect(operator.text('dashHeat')).toHaveText(/^[1-9]\d*%$/);
  await expect(operator.text('dashEnergyHelp')).toHaveText('Enter your line voltage to track energy. Open Preferences');
  await operator.setPreference('Supply_Voltage', '240');
  await expect(operator.text('dashEnergyHelp')).toContainText('Calibrate the current sensor to track energy.');
  await expect(operator.text('dashHeat')).toHaveText(/%$/);
  await operator.text('dashEnergyHelp').getByRole('link').click();
  await operator.page.waitForTimeout(3000); // It averages the current first
  await operator.text('clampCurrent').fill('30');
  await operator.text('calibrateBtn').click();
  await expect(operator.text('calibrationStatus')).toHaveText('Calibrated');
  await operator.go('#/');
  await expect(operator.text('dashHeat')).toHaveText(/^\d+%, \d\.\d kW$/);
  await expect(operator.text('dashEnergy')).toHaveText(/^\d\.\d+ kWh$/);
  await expect(operator.text('dashEnergyTitle')).toHaveText('Energy, This Profile');
  await expect(operator.text('dashEnergyNote')).toHaveText(/^test-profile, since \d/);
  await operator.setPreference('Supply_Voltage', '');
  await expect(operator.text('dashEnergyHelp')).toContainText('Enter your line voltage');
});

test(scenario('dashboard', "The last run of a profile is shown once it's over"), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await expect(operator.text('dashLastRun')).toHaveText('Not run yet');
  await operator.setSpeed(100);
  await expect(operator.text('dashRunTime')).toHaveText(/^[3-9] min$/);
  await operator.setSpeed(1);
  await operator.text('stopBtn').click();
  await expect(operator.text('dashLastRun')).toHaveText('Not run yet');
  await operator.text('sidebarClearBtn').click();
  await operator.load();
  await expect(operator.text('dashLastRun')).toHaveText(/^\d+ min$/);
  await expect(operator.text('dashLastRunNote')).toHaveText('test-profile, today');
  await operator.go('#/profiles');
  const row = operator.row('profilesTableBody', 'test-profile.json');
  await expect(row).toContainText(/\d+ mintoday/);
  await row.getByText('Edit').click();
  await operator.button('Save').click();
  await expect(row).toContainText('today, before the last edit');
});

test(scenario('dashboard', 'Run time keeps counting while the furnace catches up'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.text('jumpOpenBtn').click();
  await operator.text('jumpTemp').fill('200');
  await operator.text('jumpPasses').getByRole('button').first().click();
  await operator.page.waitForTimeout(550);
  await operator.text('jumpBtn').click();
  await operator.setSpeed(100);
  await expect(operator.text('dashRunWaiting')).toHaveText(/ min of it catching up$/);
});

test(scenario('dashboard', 'Calibrate the current sensor'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(200);
  await operator.setSpeed(10);
  await operator.go('#/preferences');
  await expect(operator.text('calibrationStatus')).toHaveText('Not calibrated yet');
  await operator.page.waitForTimeout(3000);
  await operator.text('clampCurrent').fill('33');
  await operator.text('calibrateBtn').click();
  await expect(operator.text('calibrationStatus')).toHaveText('Calibrated');
  await expect.poll(() => operator.number('dashCurrent'), { intervals: [100] }).toBeCloseTo(33, 0);
});

test(scenario('dashboard', 'New elements are learned again'), async ({ operator }) => {
  await operator.open();
  await operator.setPreference('Supply_Voltage', '240');
  await operator.pressOn();
  await operator.hold(600);
  await operator.setSpeed(10);
  await operator.go('#/preferences');
  await expect(operator.text('learnBtn')).toBeDisabled();
  await operator.page.waitForTimeout(3000);
  await operator.text('clampCurrent').fill('30');
  await operator.text('calibrateBtn').click();
  await expect(operator.text('calibrationStatus')).toHaveText('Calibrated');
  await operator.setSpeed(1);
  await operator.text('learnBtn').click();
  await operator.answer('Calibrate the element current again?', 'Calibrate Element Current');
  await expect(operator.text('calibrationStatus')).toHaveText('Calibrated');
  await operator.go('#/');
  await expect(operator.text('dashEnergy')).toHaveText('Calibrating...');
  await expect(operator.text('dashEnergyLearning')).toContainText('Nothing is lost from the total');
  await operator.setSpeed(10);
  await expect(operator.text('dashEnergy')).toHaveText(/kWh$/);
  await expect(operator.text('dashEnergyLearning')).toBeHidden();
});

test(scenario('dashboard', 'Only the controls for the current mode are shown'), async ({ operator }) => {
  await operator.open();
  const shown = async (ids: string[]) => {
    for (const id of ['loadControls', 'startControls', 'manualControls']) {
      await expect(operator.text(id)).toBeVisible({ visible: ids.includes(id) });
    }
  };
  await shown(['loadControls']);
  await operator.pressOn();
  await operator.load();
  await shown(['loadControls', 'startControls']);
  await operator.start();
  await shown([]);
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await shown(['loadControls', 'startControls']);
  await operator.setMode('manual');
  await shown(['manualControls']);
});

test(scenario('dashboard', 'Stop, the lid, and main power are shown on every page'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  for (const page of ['profiles', 'logs', 'preferences', 'system', 'about', '']) {
    await operator.go(`#/${page}`);
    await expect(operator.text('stopBtn')).toBeEnabled();
    await expect(operator.text('mainPowerOff')).toBeVisible();
    await expect(operator.text('lidPanel')).toHaveText('Lid closed');
    await expect(operator.text('lidPanel')).toHaveCSS('background-color', 'rgb(27, 122, 61)');
  }
  await operator.text('startControls').locator('.noted').hover();
  await expect(operator.text('startNote')).toBeVisible();
  await expect(operator.text('startNote')).toHaveText('The main power is off. Turn on the main contactor (K2): press ON at the furnace.');
  await operator.pressOn();
  await expect(operator.text('mainPowerOff')).toBeHidden();
  await operator.setLid(true);
  await expect(operator.text('lidPanel')).toHaveText('Lid open');
  await expect(operator.text('lidPanel')).toHaveCSS('background-color', 'rgb(255, 159, 26)');
  await expect(operator.text('startBtn')).toBeDisabled();
  await operator.text('startControls').locator('.noted').focus();
  await expect(operator.text('startNote')).toHaveText('The lid is open. Close it first.');
  await operator.disconnect();
  await expect(operator.text('lidPanel')).toHaveText('Lid unknown');
  await expect(operator.text('mainPowerOff')).toBeHidden();
});

test(scenario('dashboard', 'Progress through a run'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load();
  await expect(operator.text('progress')).toBeHidden();
  await operator.start();
  await expect(operator.text('progress')).toBeVisible();
  await expect(operator.text('dashStep')).toHaveText('1 of 2');
  await expect(operator.text('dashNow')).toHaveText('Heating to 100.0°C');
  await expect(operator.text('dashEnd')).toHaveText(/^about .*\d/);
  await operator.setSpeed(100);
  await expect(operator.text('dashNow')).toHaveText('Holding 100.0°C', { timeout: 20000 });
  await expect(operator.text('dashStepLeftTitle')).toHaveText('Left in this dwell');
  await operator.text('stopBtn').click();
  await expect(operator.text('dashNow')).toHaveText('Not running');
  await expect(operator.text('dashEndTitle')).toHaveText('Time left');
  await expect(operator.text('dashPlace')).toHaveText(/\d+ min/);
});

test.describe('touch', () => {
  test.use({ hasTouch: true, viewport: { width: 360, height: 640 } });
  test(scenario('dashboard', 'Choose a start point by tapping'), async ({ operator }) => {
    await operator.open();
    await operator.load();
    await operator.text('chartContainer').scrollIntoViewIfNeeded();
    const { x, y } = await pointOnChart(operator, 0.7, 0.6);
    await operator.page.touchscreen.tap(x, y);
    await expect(operator.text('jumpMenu')).toBeVisible();
    await expect(operator.text('jumpMenu')).toBeInViewport({ ratio: 0.99 });
    await operator.page.waitForTimeout(550);
    await operator.text('jumpBtn').tap();
    await expect(operator.text('startPlace')).toContainText('min in');
    await operator.page.touchscreen.tap(x, y);
    await expect(operator.text('jumpMenu')).toBeVisible();
    await operator.disconnect();
    await expect(operator.text('jumpMenu')).toBeHidden();
    await expect(operator.text('startPoint')).toBeHidden();
  });
});

test(scenario('dashboard', 'See the state while another tab is in front'), async ({ operator, sim }) => {
  await operator.open();
  await expect(operator.page).toHaveTitle('20°C OFF');
  await operator.run();
  await expect(operator.page).toHaveTitle(/^\d+°C RUNNING$/);
  await sim.kill();
  await expect(operator.page).toHaveTitle('NO CONNECTION');
});
