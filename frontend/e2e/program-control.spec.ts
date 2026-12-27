import { expect, scenario, test } from './furnace';

test(scenario('program-control', 'Load a program from sidebar'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await expect(operator.text('dashProgram')).toHaveText('test-program.json');
});

test(scenario('program-control', 'Load a program from Programs page'), async ({ operator }) => {
  await operator.open('#/programs');
  await operator.row('programsTableBody', 'test-program.json').getByText('Load', { exact: true }).click();
  await expect(operator.badge).toHaveText('PROFILE: LOADED');
});

test(scenario('program-control', 'Cannot start while the main contactor is open'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await expect(operator.hint).toContainText('Press ON at the furnace');
  await expect(operator.text('startBtn')).toBeDisabled();
  await operator.setMode('manual');
  await expect(operator.badge).toHaveText('MANUAL: OFF');
  await expect(operator.text('tempSetBtn')).toBeDisabled();
  await operator.pressOn();
  await expect(operator.text('tempSetBtn')).toBeEnabled();
  await operator.setMode('profile');
  await expect(operator.text('startBtn')).toBeEnabled();
  await operator.pressOff();
  await expect(operator.text('startBtn')).toBeDisabled();
});

test(scenario('program-control', 'Start a loaded program'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load();
  await operator.text('startBtn').click();
  await expect(operator.hint).toContainText('Testing the contactor and SSR');
  await expect(operator.badge).toHaveText('PROFILE: RUNNING');
  await expect(operator.text('stopBtn')).toBeEnabled();
});

test(scenario('program-control', 'Cannot load program while running'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  for (const id of ['programSelect', 'sidebarLoadBtn', 'sidebarClearBtn', 'startBtn']) {
    await expect(operator.text(id)).toBeDisabled();
  }
  await operator.go('#/programs');
  const buttons = operator.page.locator('.program-load-btn');
  await expect(buttons).toHaveCount(3);
  for (const button of await buttons.all()) {
    await expect(button).toBeDisabled();
    await expect(button).toHaveCSS('cursor', 'not-allowed');
  }
});

test(scenario('program-control', 'Stop a running program'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await expect(operator.text('dashTarget')).toHaveText('--');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('startBtn')).toBeEnabled();
  await expect(operator.text('sidebarLoadBtn')).toBeEnabled();
});

test(scenario('program-control', 'Clear/unload a loaded program'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await operator.text('sidebarClearBtn').click();
  await expect(operator.text('dashProgram')).toHaveText('--');
  await expect(operator.text('startBtn')).toBeDisabled();
});

test(scenario('program-control', 'Set manual target temperature'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.setMode('manual');
  await operator.text('tempInput').fill('500');
  await operator.text('tempSetBtn').click();
  await expect(operator.badge).toHaveText('MANUAL: ON');
  await expect(operator.text('dashTarget')).toHaveText('500.0°C');
  await operator.setSpeed(20);
  await expect.poll(async () => parseFloat(await operator.text('dashKiln').innerText())).toBeGreaterThan(30);
});

test(scenario('program-control', 'Resume a stopped program'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/, { timeout: 20000 });
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await operator.setSpeed(1);
  await operator.start();
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/);
});

test(scenario('program-control', 'Program completes when all segments finish'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.badge).toHaveText('PROFILE: COMPLETED', { timeout: 25000 });
  await expect(operator.text('dashTarget')).toHaveText('--');
  expect(parseFloat(await operator.text('dashEnergy').innerText())).toBeGreaterThan(0.1);

  await operator.go('#/logs');
  const log = operator.page.locator('#logsTableBody tr', { hasText: 'test-program.csv' });
  const [download] = await Promise.all([operator.page.waitForEvent('download'), log.getByText('Download').click()]);
  const rows = (await (await download.createReadStream()).toArray()).join('').split('\n');
  expect(rows[0]).toContain(',');
  expect(rows.length).toBeGreaterThan(10);
});

test(scenario('program-control', 'A stopped program keeps its place through a manual hold'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/, { timeout: 20000 });
  await operator.text('stopBtn').click();
  await operator.setSpeed(1);
  await operator.hold(80);
  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await operator.start();
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/);
});

test(scenario('program-control', 'Switching the furnace off at its OFF button stops the run'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.pressOff();
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await expect(operator.overlay).toBeHidden();
  await expect(operator.hint).toContainText('Press ON at the furnace');
});

test(scenario('program-control', 'Changing mode stops heating and keeps the program'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setMode('off');
  await expect(operator.badge).toHaveText('OFF');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('dashCurrent')).toHaveText('0.0 A');
  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
});

test(scenario('program-control', 'Loading a program switches to Profile mode'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.setMode('manual');
  await expect(operator.badge).toHaveText('MANUAL: OFF');
  await operator.load();
  await operator.page.waitForTimeout(1000);
  await expect(operator.badge).toHaveText('PROFILE: LOADED');
  await expect(operator.text('dashHeat')).toHaveText('0%');
});

test(scenario('program-control', 'Cannot load a program during a manual hold'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(100);
  await expect(operator.text('sidebarLoadBtn')).toBeDisabled();
});

test(scenario('program-control', 'Power is limited while the kiln is cold'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(500);
  await operator.setSpeed(100);
  let cold = 0;
  await expect.poll(async () => {
    const heat = await operator.number('dashHeat');
    // Read last, so the kiln can only be hotter than when the power was read
    if (await operator.number('dashKiln') < 250) {
      cold++;
      expect(heat).toBeLessThanOrEqual(50);
    }
    return heat;
  }, { intervals: [100], timeout: 25000 }).toBe(100);
  expect(cold).toBeGreaterThan(5);
  expect(await operator.number('dashKiln')).toBeGreaterThanOrEqual(250);
});

test(scenario('program-control', 'The profile clock waits for the kiln'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load('hardening.json');
  await operator.start();
  await operator.setSpeed(100);
  await expect(operator.hint).toContainText('Waiting for the kiln', { timeout: 15000 });
  await expect(operator.hint).not.toContainText('Waiting for the kiln', { timeout: 15000 });
});
