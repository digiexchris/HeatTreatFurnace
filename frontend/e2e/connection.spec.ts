import { expect, scenario, Simulator, test } from './furnace';

test(scenario('connection', 'Initial connection on page load'), async ({ operator }) => {
  await operator.open();
  await expect(operator.text('connectBtn')).toBeDisabled();
  await expect(operator.text('disconnectBtn')).toBeEnabled();
});

test(scenario('connection', 'Manual disconnect'), async ({ operator }) => {
  await operator.open();
  await operator.disconnect();
  await expect(operator.connection).toHaveText('Disconnected');
  await expect(operator.page.locator('.temps')).toHaveCSS('filter', 'grayscale(1)');
  await expect(operator.badge).toHaveText(/^Last reading \d/);
  await expect(operator.text('connectBtn')).toBeEnabled();
  await expect(operator.text('disconnectBtn')).toBeDisabled();
  await expect(operator.connectionBanner).toContainText('Press Connect');
  await expect(operator.connectionBanner).toContainText(/Last reading \d/);

  // It stays that way
  await operator.page.waitForTimeout(4000);
  await expect(operator.connection).toHaveText('Disconnected');
});

test(scenario('connection', 'Manual reconnect after disconnect'), async ({ operator }) => {
  await operator.open();
  await operator.disconnect();
  await operator.connect();
  await operator.expectLive();
  await expect(operator.connectionBanner).toBeHidden();
});

test(scenario('connection', 'Old readings never look live'), async ({ operator, sim }) => {
  await operator.open();
  await operator.run();
  await operator.setFault('Furnace thermocouple failed', true);
  await expect(operator.faultBanner).toBeVisible();
  await sim.kill();
  await expect(operator.connectionBanner).toContainText('Connection lost');
  await expect(operator.connectionBanner).toContainText('press OFF at the furnace');
  await expect(operator.faultBanner).toBeHidden();
  await expect(operator.page).toHaveTitle('NO CONNECTION');
  await expect(operator.page.locator('#view-dashboard .cards')).toHaveCSS('opacity', '0.85');
  await expect(operator.text('statusKiln')).toHaveText(/^\d/);
  const controls = operator.page.locator('.act :is(button, input, select):enabled:visible');
  await expect(controls).toHaveCount(0);
  for (const id of ['stopBtn', 'disconnectBtn']) await expect(operator.text(id)).toBeEnabled();
  for (const page of ['profiles', 'logs', 'preferences', 'system', 'about']) {
    await operator.go(`#/${page}`);
    await expect(operator.connectionBanner).toBeVisible();
  }
  await sim.start();
  await operator.expectLive();
  await expect(operator.connectionBanner).toBeHidden();
  await expect(operator.faultBanner).toBeVisible();
});

test(scenario('connection', 'Successful auto-reconnect'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...');
  await expect(operator.badge).toHaveText(/^Last reading \d/);
  await expect(operator.page.locator('.temps')).toHaveCSS('filter', 'grayscale(1)');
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
    await expect(operator.badge).toHaveText(/^Last reading \d/);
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
  await expect(operator.badge).toHaveText(/^Last reading \d/);
  await expect(operator.page.locator('.temps')).toHaveCSS('filter', 'grayscale(1)');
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
  await expect(operator.badge).toHaveText('Off');
  await expect(operator.hint).toContainText('Previous run interrupted at step 2 of 2');

  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('Stopped');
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
  await operator.disconnect();
  await sim.start();
  await operator.page.waitForTimeout(4000);
  await expect(operator.connection).toHaveText('Disconnected');
  await expect(operator.text('connectBtn')).toBeEnabled();
});

test(scenario('connection', 'Stop pressed while the connection is lost'), async ({ operator, page }) => {
  let isCut = false;
  await page.routeWebSocket(/\/ws$/, socket => {
    if (isCut) { void socket.close(); return; }
    const server = socket.connectToServer();
    socket.onMessage(message => { if (!isCut) server.send(message); });
    server.onMessage(message => { if (!isCut) socket.send(message); });
  });
  await operator.open();
  await operator.run();

  // Nobody knows yet that the connection is dead, so this one is lost on the way
  isCut = true;
  await operator.text('stopBtn').click();
  await expect(operator.commandError).toContainText("hasn't confirmed Stop");
  await expect(operator.text('stopPending')).toBeVisible({ timeout: 13000 });

  // Changing your mind
  await operator.button('Cancel Stop').click();
  await expect(operator.text('stopPending')).toBeHidden();
  isCut = false;
  await operator.expectLive();
  await page.waitForTimeout(1000);
  await expect(operator.badge).toHaveText('Running');

  // Pressed after Disconnect, it connects by itself
  await operator.disconnect();
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.text('stopSentBanner')).toContainText('reached the furnace');
  await operator.button('Dismiss').click();
  await expect(operator.text('stopSentBanner')).toBeHidden();
});

test(scenario('connection', 'A Stop lost on the way is sent again'), async ({ operator, page }) => {
  let isCut = false;
  await page.routeWebSocket(/\/ws$/, socket => {
    if (isCut) { void socket.close(); return; }
    const server = socket.connectToServer();
    socket.onMessage(message => { if (!isCut) server.send(message); });
    server.onMessage(message => { if (!isCut) socket.send(message); });
  });
  await operator.open();
  await operator.run();
  isCut = true;
  await operator.text('stopBtn').click();
  await expect(operator.commandError).toContainText("hasn't confirmed Stop");
  await expect(operator.text('stopPending')).toBeVisible({ timeout: 13000 });
  isCut = false;
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.text('stopSentBanner')).toBeVisible();
});

test(scenario('connection', 'Stop is repeated until the furnace confirms it'), async ({ operator, page }) => {
  let isCut = false;
  await page.routeWebSocket(/\/ws$/, socket => {
    const server = socket.connectToServer();
    socket.onMessage(message => { if (!isCut) server.send(message); });
  });
  await operator.open();
  await operator.run();
  isCut = true;
  await operator.text('stopBtn').click();
  await expect(operator.commandError).toContainText("hasn't confirmed Stop");
  await expect(operator.badge).toHaveText('Running');
  isCut = false;
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.commandError).toBeEmpty();
});

test(scenario('connection', 'Connect to a furnace at another address'), async ({ operator, sim }, info) => {
  const other = new Simulator(info.outputPath('other'), 5400 + info.parallelIndex);
  await other.start();
  try {
    await operator.open();
    await operator.load();
    await operator.openConnectionMenu();
    await expect(operator.text('furnaceAddress')).toHaveValue(new URL(sim.url).host);
    await expect(operator.text('addressResetBtn')).toBeHidden();

    // Pasted from the address bar
    await operator.setAddress(`${other.url}/#/logs`);
    await expect(operator.text('furnaceAddress')).toHaveValue(new URL(other.url).host);
    await operator.expectLive();
    await expect(operator.badge).toHaveText('Off');
    await expect(operator.text('dashProfile')).toHaveText('--');

    await operator.page.reload();
    await operator.expectLive();
    await expect(operator.badge).toHaveText('Off');
    await other.kill();
    await expect(operator.connectionBanner).toContainText(`Trying ${new URL(other.url).host}`);

    await operator.openConnectionMenu();
    await operator.text('addressResetBtn').click();
    await operator.expectLive();
    await expect(operator.badge).toHaveText('Ready');
  } finally {
    await other.kill();
  }
});

test(scenario('connection', 'A mistyped address is refused'), async ({ operator, sim }) => {
  await operator.open();
  for (const address of ['', '   ', 'my furnace', 'http://', 'furnace:99999', 'me@furnace']) {
    await operator.setAddress(address);
    await expect(operator.text('addressMessage')).toContainText('Enter a name or IP address');
  }
  await expect(operator.connection).toHaveText('Connected');
  await operator.setAddress(new URL(sim.url).host);
  await expect(operator.text('addressMessage')).toBeEmpty();
  await operator.expectLive();
});

test(scenario('connection', "A waiting Stop can't be sent to another furnace"), async ({ operator, sim }) => {
  await operator.open();
  await operator.run();
  await sim.kill();
  await expect(operator.connectionBanner).toContainText('Connection lost');
  await operator.text('stopBtn').click();
  await expect(operator.text('stopPending')).toBeVisible();
  await operator.setAddress('192.168.1.50');
  await expect(operator.text('addressMessage')).toContainText('A Stop is waiting');
  await expect(operator.text('stopPending')).toBeVisible();
});
