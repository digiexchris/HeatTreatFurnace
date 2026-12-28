import { writeFileSync } from 'node:fs';
import type { TestInfo } from '@playwright/test';
import { expect, scenario, test } from './furnace';

function firmware(info: TestInfo, firstByte: number, size = 200_000) {
  const path = info.outputPath('firmware.bin');
  writeFileSync(path, Buffer.alloc(size, 0).fill(firstByte, 0, 1));
  return path;
}

test(scenario('system-controls', 'Stop over HTTP'), async ({ operator, sim }) => {
  await operator.open();
  await operator.run();
  const reply = await sim.post('/api/stop');
  expect(reply.status).toBe(200);
  expect(await reply.json()).toEqual({ success: true });
  await expect(operator.badge).toHaveText('Stopped');
  expect((await sim.post('/api/other')).status).toBe(404);
});

test(scenario('system-controls', "Other websites can't control the furnace"), async ({ operator, page, sim }) => {
  await operator.open();
  await operator.run();
  await page.route('http://example.test/', route => route.fulfill({ contentType: 'text/html', body: 'Another website' }));
  const other = await page.context().newPage();
  await other.route('http://example.test/', route => route.fulfill({ contentType: 'text/html', body: 'Another website' }));
  await other.goto('http://example.test/');
  for (const path of ['/api/stop', '/update-firmware']) {
    expect((await sim.post(path, { headers: { Origin: 'http://example.test' } })).status).toBe(403);
    await other.evaluate(url => fetch(url, { method: 'POST', mode: 'no-cors' }).catch(() => null), sim.url + path);
  }
  await page.waitForTimeout(1500);
  await expect(operator.badge).toHaveText('Running');
});

test(scenario('system', 'Upload firmware'), async ({ operator }, info) => {
  await operator.open('#/system');
  await operator.text('firmwareFile').setInputFiles(firmware(info, 0xE9, 1_200_000));
  await operator.button('Upload Firmware').click();
  await expect(operator.text('askMessage')).toContainText('firmware.bin');
  await operator.answer('Upload firmware?', 'Upload');
  await expect(operator.text('firmwareStatus')).toContainText('Update successful. The furnace is rebooting');
  await expect(operator.connection).toHaveText('Reconnecting...');
  await operator.expectLive();
  await expect(operator.text('firmwareStatus')).toHaveText(/Updated from version (\S+) to \1-update1\./);
});

test(scenario('system', 'Cancel firmware upload'), async ({ operator }, info) => {
  await operator.open('#/system');
  await operator.text('firmwareFile').setInputFiles(firmware(info, 0xE9));
  await operator.button('Upload Firmware').click();
  await operator.answer('Upload firmware?', 'Cancel');
  await operator.page.waitForTimeout(1500);
  await expect(operator.text('firmwareStatus')).toBeEmpty();
  await expect(operator.connection).toHaveText('Connected');
});

test(scenario('system', 'Refuse an unsuitable firmware upload'), async ({ operator }, info) => {
  await operator.open('#/system');
  const upload = async (path: string) => {
    await operator.text('firmwareFile').setInputFiles(path);
    await operator.button('Upload Firmware').click();
    await operator.answer('Upload firmware?', 'Upload');
  };
  await upload(firmware(info, 0x00));
  await expect(operator.text('firmwareStatus')).toContainText("isn't an ESP32 firmware file");
  await upload(firmware(info, 0xE9, 3_000_000));
  await expect(operator.text('firmwareStatus')).toContainText('too large');
  await operator.go('#/');
  await operator.load();
  await operator.go('#/system');
  await upload(firmware(info, 0xE9));
  await expect(operator.text('firmwareStatus')).toContainText('Set the mode to Off');
  await expect(operator.connection).toHaveText('Connected');
});

test(scenario('system', 'See what each part is doing'), async ({ operator, page }) => {
  await operator.open('#/system');
  const row = (name: string) => page.locator('.status-list li', { has: page.getByText(name, { exact: true }) });
  await expect(row('Main contactor (K2)')).toContainText('Open, main power is off');
  await expect(row('SSR')).toContainText('Off');
  await expect(row('Current sensor')).toContainText('Not calibrated');
  await expect(row('Last fault')).toContainText('None since startup');
  await expect(row('Firmware')).toContainText(/dev-|\d+\.\d+/);
  await expect(row('Running for')).toBeVisible();
  await expect(row('Storage free')).toContainText('% of 960 kB');
  // The simulator has none of these
  for (const name of ['Wi-Fi', 'Watchdog', 'Memory free']) await expect(row(name)).toHaveCount(0);
  await expect(operator.text('technicalDetails')).toBeHidden();

  await operator.go('#/');
  await operator.run();
  await operator.go('#/system');
  await expect(row('Main contactor (K2)')).toContainText('Closed');
  await expect(row('Heater contactor (K1)')).toContainText('Closed');
  await expect(row('SSR')).toContainText(/Switching, on for \d+% of the time/);
  await operator.setLid(true);
  await expect(row('Lid')).toContainText('Open');
  await expect(row('Heater contactor (K1)')).toContainText('because the lid is open');
  await operator.setLid(false);

  await operator.setFault('SSR stuck on', true);
  await expect(row('SSR')).toContainText('Stuck on', { timeout: 30_000 });
  await expect(row('Last fault')).toContainText('Error 301');
  await expect(operator.text('currentNow')).toContainText('but the SSR should be off');
  await operator.setFault('SSR stuck on', false);
  await operator.button('Clear Fault').click();
  await expect(row('Last fault')).toContainText('Error 301, cleared');
});

test(scenario('system', 'See recent readings'), async ({ operator, page }) => {
  await operator.open('#/system');
  await expect(operator.text('currentNow')).toHaveText('0.0 A, not heating');
  await expect(operator.text('energySection')).toBeHidden();
  await operator.go('#/');
  await operator.run();
  await operator.setSpeed(10);
  await operator.go('#/system');
  // Steady, although the SSR switches ten times a second
  for (let i = 0; i < 10; i++) {
    await expect(operator.text('currentNow')).toHaveText(/^30\.0 A while on, for \d+% of the time$/);
    await page.waitForTimeout(100);
  }
  await expect.poll(() => page.locator('#currentPlot .bars').count()).toBeGreaterThan(5);
  await expect(page.locator('#tempPlot .line')).toHaveCount(1);
  await expect(page.locator('#boardPlot .line')).toHaveCount(1);
});

test(scenario('system', 'WebSocket log toggle state persists'), async ({ operator }) => {
  await operator.open('#/system');
  await expect(operator.text('wsLogContainer')).toBeHidden();
  await operator.text('wsLogEnabled').check();
  await operator.page.reload();
  await expect(operator.text('wsLogEnabled')).toBeChecked();
  await expect(operator.text('wsLogContainer')).toBeVisible();
});

test(scenario('simulator', 'Time scale persists across page reloads'), async ({ operator }) => {
  await operator.open();
  await expect(operator.text('simulatorBadge')).toBeVisible();
  await expect(operator.text('timeScaleLabel')).toHaveText('1.0x');
  await operator.setSpeed(5);
  await operator.page.waitForTimeout(700);
  await operator.page.reload();
  await expect(operator.text('timeScaleLabel')).toHaveText('5.0x');
});
