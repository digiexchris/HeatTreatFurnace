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

test(scenario('debug', 'Upload firmware'), async ({ operator }, info) => {
  await operator.open('#/debug');
  await operator.text('firmwareFile').setInputFiles(firmware(info, 0xE9, 1_200_000));
  await operator.button('Upload Firmware').click();
  expect(operator.dialogs[0]).toContain('firmware.bin');
  await expect(operator.text('firmwareStatus')).toContainText('Update successful. The furnace is rebooting');
  await expect(operator.connection).toHaveText('Reconnecting...');
  await operator.expectLive();
});

test(scenario('debug', 'Cancel firmware upload'), async ({ operator }, info) => {
  await operator.open('#/debug');
  operator.answer = { accept: false };
  await operator.text('firmwareFile').setInputFiles(firmware(info, 0xE9));
  await operator.button('Upload Firmware').click();
  await operator.page.waitForTimeout(1500);
  await expect(operator.text('firmwareStatus')).toBeEmpty();
  await expect(operator.connection).toHaveText('Connected');
});

test(scenario('debug', 'Refuse an unsuitable firmware upload'), async ({ operator }, info) => {
  await operator.open('#/debug');
  const upload = async (path: string) => {
    await operator.text('firmwareFile').setInputFiles(path);
    await operator.button('Upload Firmware').click();
  };
  await upload(firmware(info, 0x00));
  await expect(operator.text('firmwareStatus')).toContainText("isn't an ESP32 firmware file");
  await upload(firmware(info, 0xE9, 3_000_000));
  await expect(operator.text('firmwareStatus')).toContainText('too large');
  await operator.go('#/');
  await operator.load();
  await operator.go('#/debug');
  await upload(firmware(info, 0xE9));
  await expect(operator.text('firmwareStatus')).toContainText('Set the mode to Off');
  await expect(operator.connection).toHaveText('Connected');
});

test(scenario('debug', 'View system information'), async ({ operator }) => {
  await operator.open('#/debug');
  await expect(operator.text('debugTable')).toContainText('VERSION');
});

test(scenario('debug', 'WebSocket log toggle state persists'), async ({ operator }) => {
  await operator.open('#/debug');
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
