import { expect, scenario, test } from './furnace';

const LOST = ['statusKiln', 'statusTarget', 'statusEnv', 'statusHeat'];

test(scenario('connection', 'Initial connection on page load'), async ({ operator }) => {
  await operator.open();
  await expect(operator.text('connectBtn')).toBeDisabled();
  await expect(operator.text('disconnectBtn')).toBeEnabled();
});

test(scenario('connection', 'Manual disconnect'), async ({ operator }) => {
  await operator.open();
  await operator.text('disconnectBtn').click();
  await expect(operator.connection).toHaveText('Disconnected');
  for (const id of LOST) await expect(operator.text(id)).toHaveText('N/A');
  await expect(operator.badge).toHaveText('OFFLINE');
  await expect(operator.text('connectBtn')).toBeEnabled();
  await expect(operator.text('disconnectBtn')).toBeDisabled();
  await expect(operator.text('chartConnectionLost')).toBeVisible();

  // It stays that way
  await operator.page.waitForTimeout(4000);
  await expect(operator.connection).toHaveText('Disconnected');
});

test(scenario('connection', 'Manual reconnect after disconnect'), async ({ operator }) => {
  await operator.open();
  await operator.text('disconnectBtn').click();
  await operator.text('connectBtn').click();
  await operator.expectLive();
  await expect(operator.text('chartConnectionLost')).toBeHidden();
});

test(scenario('connection', 'Successful auto-reconnect'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...');
  await expect(operator.text('statusKiln')).toHaveText('N/A');
  await expect(operator.text('connectBtn')).toBeDisabled();
  await expect(operator.text('disconnectBtn')).toBeEnabled();
  await sim.start();
  await operator.expectLive();
  await expect(operator.row('profilesTableBody', 'test-profile.json')).toBeVisible();
});

test(scenario('connection', 'Keep reconnecting however long it takes'), async ({ operator, page, sim }) => {
  await page.clock.install();
  await operator.open();
  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...');
  let attempts = 0;
  page.on('websocket', () => { attempts++; });
  for (let i = 0; i < 15; i++) {
    const before = attempts;
    await page.clock.fastForward(20_000);
    await expect.poll(() => attempts, { intervals: [20] }).toBeGreaterThan(before);
    await expect(operator.badge).toHaveText('OFFLINE');
    await page.waitForTimeout(30);
  }
  await expect(operator.connection).toHaveText('Reconnecting...');
  await sim.start();
  await page.clock.runFor(3000);
  await operator.expectLive();
});

test(scenario('connection', 'The furnace goes silent without closing the connection'), async ({ operator, page }) => {
  let isSilent = false;
  await page.routeWebSocket(/\/ws$/, socket => {
    const server = socket.connectToServer();
    socket.onMessage(message => server.send(message));
    server.onMessage(message => { if (!isSilent) socket.send(message); });
  });
  await operator.open();
  isSilent = true;
  await expect(operator.connection).toHaveText('Reconnecting...', { timeout: 13000 });
  await expect(operator.text('statusKiln')).toHaveText('N/A');
  isSilent = false;
  await operator.expectLive();
});

test(scenario('connection', 'Recover a run after a power cut'), async ({ operator, sim }) => {
  await operator.open();
  await operator.run();
  await operator.setSpeed(100);
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/, { timeout: 20000 });
  await sim.kill();
  await sim.start();
  await operator.expectLive();
  await expect(operator.badge).toHaveText('OFF');
  await expect(operator.hint).toContainText('Previous run interrupted at step 2 of 2');

  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await expect(operator.hint).toContainText('Press ON at the furnace');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await operator.pressOn();
  await operator.start();
  await expect(operator.text('dashStep')).toHaveText(/^2 of 2/);
});

test(scenario('connection', 'Cancel auto-reconnect by clicking Disconnect'), async ({ operator, sim }) => {
  await operator.open();
  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...');
  await operator.text('disconnectBtn').click();
  await sim.start();
  await operator.page.waitForTimeout(4000);
  await expect(operator.connection).toHaveText('Disconnected');
  await expect(operator.text('connectBtn')).toBeEnabled();
});
