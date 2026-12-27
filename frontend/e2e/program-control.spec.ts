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
  await expect(operator.hint).toContainText('press ON at the furnace');
  if (await operator.text('startBtn').isEnabled()) {
    await operator.text('startBtn').click();
    await expect(operator.commandError).toContainText('ON');
  }
  await expect(operator.badge).toHaveText('PROFILE: LOADED');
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
