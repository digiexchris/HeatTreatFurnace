import { expect, scenario, test } from './furnace';

test(scenario('profile-control', 'Load a profile from sidebar'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await expect(operator.text('dashProfile')).toHaveText('test-profile');
});

test(scenario('profile-control', 'Load a profile from Profiles page'), async ({ operator }) => {
  await operator.open('#/profiles');
  await operator.row('profilesTableBody', 'test-profile.json').getByText('Load', { exact: true }).click();
  await expect(operator.badge).toHaveText('Ready');
});

test(scenario('profile-control', 'Cannot start while the main contactor is open'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await expect(operator.hint).toContainText('Press ON at the furnace');
  await expect(operator.text('startBtn')).toBeDisabled();
  await operator.setMode('manual');
  await expect(operator.badge).toHaveText('Ready');
  await expect(operator.text('tempSetBtn')).toBeDisabled();
  await operator.pressOn();
  await expect(operator.text('tempSetBtn')).toBeEnabled();
  await operator.setMode('profile');
  await expect(operator.text('startBtn')).toBeEnabled();
  await operator.pressOff();
  await expect(operator.text('startBtn')).toBeDisabled();
});

test(scenario('profile-control', 'Start a loaded profile'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load();
  await operator.text('startBtn').click();
  await expect(operator.hint).toContainText('Testing the heater contactor (K1) and SSR');
  await expect(operator.badge).toHaveText('Running');
  await expect(operator.text('stopBtn')).toBeEnabled();
});

test(scenario('profile-control', 'Cannot load profile while running'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  for (const id of ['profileSelect', 'sidebarLoadBtn', 'sidebarClearBtn', 'startBtn']) {
    await expect(operator.text(id)).toBeDisabled();
  }
  await operator.go('#/profiles');
  const buttons = operator.page.locator('.profile-load-btn');
  await expect(buttons).toHaveCount(3);
  for (const button of await buttons.all()) {
    await expect(button).toBeDisabled();
    await expect(button).toHaveCSS('cursor', 'not-allowed');
  }
});

test(scenario('profile-control', 'Stop a running profile'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.text('statusTarget')).toHaveText('--');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('startBtn')).toBeEnabled();
  await expect(operator.text('sidebarLoadBtn')).toBeEnabled();
});

test(scenario('profile-control', 'Clear/unload a loaded profile'), async ({ operator }) => {
  await operator.open();
  await operator.load();
  await operator.text('sidebarClearBtn').click();
  await expect(operator.text('dashProfile')).toHaveText('--');
  await expect(operator.text('startBtn')).toBeDisabled();
});

test(scenario('profile-control', 'Set manual target temperature'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.setMode('manual');
  await operator.text('tempInput').fill('500');
  await operator.text('tempSetBtn').click();
  await expect(operator.badge).toHaveText('Holding');
  await expect(operator.text('statusTarget')).toHaveText('500.0°C');
  await operator.setSpeed(20);
  await expect.poll(async () => parseFloat(await operator.text('statusKiln').innerText())).toBeGreaterThan(30);
});

test(scenario('profile-control', 'Resume a stopped profile'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/, { timeout: 20000 });
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await operator.setSpeed(1);
  await operator.start();
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/);
});

test(scenario('profile-control', 'Profile completes when all segments finish'), async ({ operator }) => {
  await operator.open();
  await operator.setPreference('Supply_Voltage', '240');
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.badge).toHaveText('Finished', { timeout: 25000 });
  await expect(operator.text('statusTarget')).toHaveText('--');
  await expect(operator.text('dashLastRun')).toHaveText(/\d+ min$/);

  await operator.go('#/logs');
  const log = operator.page.locator('#logsTableBody tr', { hasText: 'test-profile.csv' });
  const [download] = await Promise.all([operator.page.waitForEvent('download'), log.getByText('Download').click()]);
  const rows = (await (await download.createReadStream()).toArray()).join('').split('\n');
  expect(rows[0]).toContain(',');
  expect(rows.length).toBeGreaterThan(10);
});

test(scenario('profile-control', 'A stopped profile keeps its place through a manual hold'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/, { timeout: 20000 });
  await operator.text('stopBtn').click();
  await operator.setSpeed(1);
  await operator.hold(80);
  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('Stopped');
  await operator.start();
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/);
});

test(scenario('profile-control', 'Switching the furnace off at its OFF button stops the run'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.pressOff();
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.faultBanner).toBeHidden();
  await expect(operator.hint).toContainText('Press ON at the furnace');
});

test(scenario('profile-control', 'Changing mode stops heating and keeps the profile'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setMode('off');
  await expect(operator.badge).toHaveText('Off');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('dashCurrent')).toHaveText('0.0 A');
  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('Stopped');
});

test(scenario('profile-control', 'Loading a profile switches to Profile mode'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.setMode('manual');
  await expect(operator.badge).toHaveText('Ready');
  await operator.go('#/profiles');
  await operator.row('profilesTableBody', 'test-profile.json').getByText('Load', { exact: true }).click();
  await expect(operator.modeButton('profile')).toHaveAttribute('aria-pressed', 'true');
  await operator.page.waitForTimeout(1000);
  await expect(operator.badge).toHaveText('Ready');
  await expect(operator.text('dashHeat')).toHaveText('0%');
});

test(scenario('profile-control', 'Cannot load a profile during a manual hold'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(100);
  await expect(operator.text('sidebarLoadBtn')).toBeDisabled();
});

test(scenario('profile-control', 'Power is limited while the furnace is cold'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(500);
  await operator.setSpeed(100);
  let cold = 0;
  await expect.poll(async () => {
    const heat = await operator.number('dashHeat');
    // Read last, so the kiln can only be hotter than when the power was read
    if (await operator.number('statusKiln') < 250) {
      cold++;
      expect(heat).toBeLessThanOrEqual(50);
    }
    return heat;
  }, { intervals: [100], timeout: 25000 }).toBe(100);
  expect(cold).toBeGreaterThan(5);
  expect(await operator.number('statusKiln')).toBeGreaterThanOrEqual(250);
});

test(scenario('profile-control', 'The profile clock waits for the furnace'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load('hardening.json');
  await operator.start();
  await operator.setSpeed(100);
  await expect(operator.hint).toContainText('Waiting for the furnace', { timeout: 15000 });
  await expect(operator.hint).not.toContainText('Waiting for the furnace', { timeout: 15000 });
});
