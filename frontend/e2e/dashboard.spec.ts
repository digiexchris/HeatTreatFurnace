import { expect, scenario, test } from './furnace';

const SENSOR = 'Kiln thermocouple failed';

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
  for (const line of ['Kiln', 'Target', 'Env', 'Case']) await expect(operator.text('chartLegend')).toContainText(line);
});

test(scenario('dashboard', 'Fault banner shows what went wrong'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await expect.poll(async () => parseFloat(await operator.text('dashHeat').innerText())).toBeGreaterThan(0);
  await operator.setFault(SENSOR, true);
  await expect(operator.badge).toHaveText(/^Fault \d{3}$/);
  await expect(operator.faultBanner).toBeVisible();
  await expect(operator.text('errorMessage')).toHaveText(/\d{3}/);
  await expect(operator.faultBanner).toContainText('press ON at the furnace');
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
  for (const page of ['profiles', 'logs', 'preferences', 'debug', 'about']) {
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
    await expect(operator.text(id)).toHaveCSS('background-color', 'rgb(42, 42, 49)');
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
  for (const page of ['profiles', 'logs', 'preferences', 'debug', 'about', '']) {
    await operator.go(`#/${page}`);
    await expect(operator.text('stopBtn')).toBeEnabled();
    await expect(operator.text('mainPowerOff')).toBeVisible();
    await expect(operator.text('lidPanel')).toHaveText('Lid closed');
    await expect(operator.text('lidPanel')).toHaveCSS('background-color', 'rgb(27, 122, 61)');
  }
  await operator.text('startControls').locator('.noted').hover();
  await expect(operator.text('startNote')).toBeVisible();
  await expect(operator.text('startNote')).toHaveText('The main power is off. Turn on the main contactor: press ON at the furnace.');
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

for (const [name, width, height] of [['phone', 360, 640], ['phone sideways', 844, 390], ['tablet', 768, 1024], ['tablet sideways', 1024, 768], ['desktop', 1366, 768]] as const) {
  test(`${scenario('dashboard', 'The page fits common screen sizes')} (${name})`, async ({ operator }) => {
    await operator.page.setViewportSize({ width, height });
    await operator.open();
    await operator.run();
    await operator.setLid(true);
    await expect(operator.badge).toHaveText('Paused');
    for (const page of ['', 'profiles', 'logs', 'preferences', 'debug', 'about']) {
      await operator.go(`#/${page}`);
      await expect(operator.text(`view-${page || 'dashboard'}`)).toBeVisible();
      for (const id of ['stopBtn', 'statusKiln', 'statusBadge', 'lidPanel']) await expect(operator.text(id)).toBeInViewport({ ratio: 1 });
      const tooWide = await operator.page.evaluate(() => [...document.querySelectorAll<HTMLElement>('body, .content, .top, .nav, .card, .act *')]
        .filter(el => el.offsetParent && el.scrollWidth > el.clientWidth + 1 && !el.matches('span, .note, .sr-only, input, select, svg *'))
        .map(el => `${el.tagName}#${el.id}.${el.className} ${el.scrollWidth} > ${el.clientWidth}`));
      expect(tooWide).toEqual([]);
    }
  });
}
