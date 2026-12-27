import { expect, scenario, test } from './furnace';

const SENSOR = 'Kiln thermocouple failed';

test(scenario('dashboard', 'Status bar displays current state'), async ({ operator }) => {
  await operator.open();
  await expect(operator.text('statusEnv')).toHaveText(/^\d+\.\d°C$/);
  await expect(operator.text('statusHeat')).toHaveText('0%');
  await expect(operator.badge).toHaveText('OFF');
});

test(scenario('dashboard', 'Temperature chart displays history'), async ({ operator }) => {
  await operator.open();
  await expect(operator.page.locator('#chartContainer canvas')).toBeVisible();
  for (const line of ['Kiln', 'Target', 'Env', 'Case']) await expect(operator.text('chartLegend')).toContainText(line);
});

test(scenario('dashboard', 'Fault overlay shows what went wrong'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await expect.poll(async () => parseFloat(await operator.text('dashHeat').innerText())).toBeGreaterThan(0);
  await operator.setFault(SENSOR, true);
  await expect(operator.badge).toHaveText('FAULT');
  await expect(operator.overlay).toBeVisible();
  await expect(operator.text('errorMessage')).toHaveText(/\d{3}/);
  await expect(operator.overlay).toContainText('press ON at the furnace');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('dashCurrent')).toHaveText('0.0 A');
});

test(scenario('dashboard', 'Fault overlay persists on page reload'), async ({ operator }) => {
  await operator.open();
  await operator.setFault(SENSOR, true);
  await expect(operator.overlay).toBeVisible();
  const message = await operator.text('errorMessage').innerText();
  await operator.page.reload();
  await expect(operator.overlay).toBeVisible();
  await expect(operator.text('errorMessage')).toHaveText(message);
});

test(scenario('dashboard', 'Only Clear Fault clears a fault'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await operator.setFault(SENSOR, true);
  await expect(operator.badge).toHaveText('FAULT');
  for (const id of ['startBtn', 'sidebarLoadBtn']) await expect(operator.text(id)).toBeDisabled();
  for (const mode of ['off', 'profile'] as const) {
    await operator.setMode(mode);
    await operator.page.waitForTimeout(700);
    await expect(operator.badge).toHaveText('FAULT');
  }
  await operator.text('clearFaultBtn').click();
  await expect(operator.commandError).not.toBeEmpty();
  await expect(operator.badge).toHaveText('FAULT');
  await operator.setFault(SENSOR, false);
  await operator.text('clearFaultBtn').click();
  await expect(operator.overlay).toBeHidden();
  await expect(operator.badge).toHaveText('OFF');
});

test(scenario('dashboard', 'Calibrate the current sensor'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(200);
  await expect(operator.text('calibrationStatus')).toHaveText('(uncalibrated)');
  await operator.setSpeed(10);
  await operator.page.waitForTimeout(3000);
  await operator.text('clampCurrent').fill('33');
  await operator.text('calibrateBtn').click();
  await expect(operator.text('calibrationStatus')).toBeEmpty();
  await expect.poll(() => operator.number('dashCurrent'), { intervals: [100] }).toBeCloseTo(33, 0);
});
