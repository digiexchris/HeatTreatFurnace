import { expect, scenario, test } from './furnace';

test(scenario('simulator', 'Change what the furnace is like'), async ({ operator, page }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(500);
  await expect(operator.text('dashCurrent')).toHaveText('30.0 A');
  await operator.setCondition('Line voltage', 90);
  await expect(operator.text('dashCurrent')).toHaveText('27.0 A');
  await operator.setCondition('Line voltage', 100);
  await operator.setCondition('Element wear', 20);
  await expect(operator.text('dashCurrent')).toHaveText('24.0 A');

  await page.locator('summary', { hasText: 'Conditions' }).click();
  const wear = page.getByLabel('Element wear');
  await wear.fill('200');
  await wear.press('Enter');
  await wear.blur();
  await expect(wear).toHaveValue('90');
  const room = page.getByLabel('Room temperature');
  await expect(room).toHaveValue('20');
  await page.getByRole('button', { name: '°F' }).click();
  await expect(room).toHaveValue('68');
  await room.fill('86');
  await room.press('Enter');
  await room.blur();
  await page.getByRole('button', { name: '°C' }).click();
  await expect(room).toHaveValue('30');
});

for (const [part, slowMs, codes] of [['SSR switching time', 70, /Fault 30[12]/], ['K1 switching time', 400, /Fault 401/]] as const) {
  test(`${scenario('simulator', 'Parts that switch too slowly')} (${part})`, async ({ operator }) => {
    await operator.open();
    await operator.setCondition(part, slowMs);
    await operator.pressOn();
    await operator.setMode('manual');
    await operator.text('tempInput').fill('500');
    await operator.text('tempSetBtn').click();
    await operator.setSpeed(10); // It takes three checks, 5 s apart
    await expect(operator.badge).toHaveText(codes, { timeout: 15000 });
  });
}

test(scenario('simulator', 'The lid switch or its wiring fails'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  for (const fault of ['Lid switch chattering', 'Lid switch disconnected']) {
    await operator.setFault(fault, true);
    await expect(operator.badge).toHaveText('Paused');
    await operator.setFault(fault, false);
    await expect(operator.badge).toHaveText('Running', { timeout: 10000 });
  }
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await operator.setFault('Lid switch contacts disagree', true);
  await operator.text('startBtn').click();
  await operator.expectFault(401);
});

test(scenario('simulator', 'Closing the lid just before the time limit'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(300);
  await operator.setLid(true);
  await operator.setSpeed(50);
  await expect(operator.hint).toContainText('stops in 3 min', { timeout: 60000 });
  await operator.setSpeed(1);
  await operator.setLid(false);
  await expect(operator.badge).toHaveText('Holding', { timeout: 10000 });
});

test(scenario('simulator', 'A furnace too weak for its profile'), async ({ operator, page }) => {
  await operator.open();
  await operator.setCondition('Heater power', 50);
  await operator.pressOn();
  await operator.load();
  await operator.text('jumpOpenBtn').click();
  await operator.text('jumpTemp').fill('100');
  await operator.text('jumpPasses').getByRole('button').first().click();
  await page.waitForTimeout(550);
  await operator.text('jumpBtn').click();
  await operator.start();
  await expect(operator.hint).toContainText('Waiting for the');
  await expect(operator.text('chartLegend').getByText('Catching Up To Profile')).toBeVisible();
  await operator.setSpeed(50);
  await expect(operator.text('dashRunWaiting')).toHaveText(/^[3-9] min of it catching up$/, { timeout: 30000 });
  await operator.setSpeed(1);
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  const runTime = await operator.text('dashRunTime').innerText();
  await operator.text('sidebarClearBtn').click();
  await operator.load();
  await expect(operator.text('dashLastRun')).toHaveText(runTime);
  await operator.go('#/logs');
  await page.locator('#logsTableBody tr').first().getByRole('button', { name: 'View Chart' }).click();
  await expect(operator.text('logEvents')).toContainText(/Catching up to the profile\. Added \d+ min/);
});

test(scenario('simulator', 'Worn elements bring a reminder to calibrate'), async ({ operator, page }, info) => {
  test.setTimeout(120000);
  await operator.open();
  await operator.setCondition('Heat needed to warm up', 20);
  await operator.pressOn();
  // Heat through several 50 degree bands, then cool down for the next run
  const heatAndCool = async (isCalibrating = false) => {
    await operator.hold(300);
    if (isCalibrating) {
      await operator.setSpeed(10); // Calibrating averages the current first
      await operator.go('#/preferences');
      await page.waitForTimeout(3000);
      await operator.text('clampCurrent').fill('30');
      await operator.text('calibrateBtn').click();
      await expect(operator.text('calibrationStatus')).toHaveText('Calibrated');
      await operator.go('#/');
    }
    await operator.setSpeed(100);
    await expect.poll(() => operator.number('statusKiln'), { intervals: [100], timeout: 20000 }).toBeGreaterThan(280);
    await operator.text('stopBtn').click();
    await expect(operator.badge).toHaveText('Ready');
    await operator.setLid(true);
    await expect.poll(() => operator.number('statusKiln'), { intervals: [100], timeout: 20000 }).toBeLessThan(60);
    await operator.setLid(false);
  };
  await heatAndCool(true);
  await operator.setCondition('Element wear', 13);
  const banner = operator.text('driftBanner');
  for (let run = 0; run < 4; run++) await heatAndCool();
  await expect(banner).toBeHidden();
  await heatAndCool();
  await expect(banner).toContainText('Element current has changed by 10% since calibration');
  await page.screenshot({ path: info.outputPath('drift.png') });
  await page.setViewportSize({ width: 390, height: 844 });
  await page.screenshot({ path: info.outputPath('drift-phone.png') });
  await banner.getByRole('button', { name: 'Dismiss' }).click();
  await expect(banner).toBeHidden();
  await page.reload();
  await operator.expectLive();
  await expect(banner).toBeHidden();
});

test(scenario('simulator', 'Start with the furnace hotter than the start temperature'), async ({ operator }) => {
  await operator.open();
  await operator.setCondition('Room temperature', 40);
  await operator.setCondition('Heat needed to warm up', 20);
  await operator.pressOn();
  await operator.hold(150);
  await operator.setSpeed(20);
  await expect.poll(() => operator.number('statusKiln'), { timeout: 20000 }).toBeGreaterThan(130);
  await operator.text('stopBtn').click();
  await operator.setMode('profile');
  await operator.load();
  await operator.start();
  await expect(operator.hint).toContainText('Waiting for the');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await operator.setSpeed(100);
  await expect(operator.hint).not.toContainText('Waiting for the', { timeout: 40000 });
  await expect(operator.badge).toHaveText('Running');
});
