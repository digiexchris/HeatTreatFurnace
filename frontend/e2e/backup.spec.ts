import { readFileSync } from 'node:fs';
import { expect, Operator, scenario, test } from './furnace';

const result = (operator: Operator) => operator.text('backupResult');

async function download(operator: Operator) {
  const [file] = await Promise.all([operator.page.waitForEvent('download'), operator.text('backupBtn').click()]);
  await expect(operator.text('backupBtn')).toBeEnabled();
  return { name: file.suggestedFilename(), data: JSON.parse(readFileSync(await file.path(), 'utf8')) };
}

const restore = (operator: Operator, content: unknown) => operator.text('restoreFile').setInputFiles({
  name: 'backup.json', mimeType: 'application/json', buffer: Buffer.from(typeof content === 'string' ? content : JSON.stringify(content)),
});

const question = (operator: Operator) => operator.page.getByRole('dialog');
const confirm = (operator: Operator) => question(operator).getByRole('button', { name: 'Replace' }).click();

test(scenario('backup', 'Download a backup'), async ({ operator, sim }) => {
  await operator.open('#/preferences');
  const { name, data } = await download(operator);
  expect(name).toMatch(/^backup-\d{4}-\d\d-\d\d\.json$/);
  expect(data.preferences.MAX_Temperature).toBe('1200');
  expect(JSON.stringify(data)).not.toContain('Password');
  expect(data.profiles['test-profile.json']).toEqual(JSON.parse(sim.profile('test-profile.json')));
  expect(data.measurements.calibration).toContain('calibrated = 0');
  expect(data.measurements.elements).toContain('current_27 = ');
  expect(data.measurements.lastRuns).toContain('checksum');
});

test(scenario('backup', 'Restore a backup'), async ({ operator, sim }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(200);
  await operator.setSpeed(10);
  await operator.go('#/preferences');
  await operator.page.waitForTimeout(3000);
  await operator.text('clampCurrent').fill('30');
  await operator.text('calibrateBtn').click();
  await expect(operator.text('calibrationStatus')).toHaveText('Calibrated');
  await operator.text('stopBtn').click();
  await operator.setPreference('PID_Kp', '33');
  await operator.go('#/preferences');
  const { data } = await download(operator);
  expect(data.measurements.calibration).toContain('calibrated = 1');

  await operator.setPreference('PID_Kp', '44');
  await operator.setPreference('Equipment_Type', '1');
  await operator.go('#/profiles');
  await operator.row('profilesTableBody', 'test-profile').getByRole('button', { name: 'Delete' }).click();
  await operator.page.getByRole('dialog').getByRole('button', { name: /Delete/ }).click();
  await expect.poll(() => sim.hasProfile('test-profile.json')).toBe(false);

  await operator.go('#/preferences');
  const extra = { ...data, preferences: { ...data.preferences, Old_Setting: '1' } };
  delete extra.preferences.Supply_Voltage;
  await restore(operator, extra);
  await expect(question(operator)).toContainText("This can't be undone.");
  await expect(question(operator)).toContainText('sensor calibration, the element current curve,');
  await expect(question(operator)).not.toContainText('test-profile');
  await expect(operator.text('pref_PID_Kp')).toHaveValue('44');
  await confirm(operator);
  await expect(result(operator)).toContainText(`Restored the preferences, ${Object.keys(data.profiles).length} profiles, sensor calibration, element current curve, and last runs.`);
  await expect(result(operator)).toContainText("Not used, because this version doesn't have them: Old_Setting.");
  await expect(operator.text('pref_PID_Kp')).toHaveValue('33');
  await expect(operator.text('pref_Equipment_Type')).toHaveValue('0');
  await expect(operator.text('prefsCount')).toHaveText('');
  expect(JSON.parse(sim.profile('test-profile.json'))).toEqual(data.profiles['test-profile.json']);

  // It's kept through a restart, and is the same as the first
  await operator.page.waitForTimeout(500);
  await sim.kill();
  await sim.start();
  await operator.expectLive();
  const again = (await download(operator)).data;
  expect({ ...again, created: '' }).toEqual({ ...data, created: '' });
});

test(scenario('backup', 'Cancel a restore'), async ({ operator, sim }) => {
  await operator.open('#/preferences');
  const { data } = await download(operator);
  const before = sim.profile('test-profile.json');
  const other = structuredClone(data);
  other.preferences.PID_Kp = '44';
  other.profiles['test-profile.json'].segments[0].target += 1;
  for (const cancel of [
    () => question(operator).getByRole('button', { name: 'Cancel' }).click(),
    () => operator.page.keyboard.press('Escape'),
  ]) {
    await restore(operator, other);
    await expect(question(operator)).toContainText('test-profile');
    await expect(question(operator)).toContainText('backup.json, made ');
    await cancel();
    await expect(result(operator)).toHaveText('Restore cancelled. Nothing has changed.');
    await expect(operator.text('restoreBtn')).toBeEnabled();
  }
  expect(sim.profile('test-profile.json')).toBe(before);
  expect({ ...(await download(operator)).data, created: '' }).toEqual({ ...data, created: '' });
});

test('The restore question fits every screen, however many profiles it lists', async ({ operator }) => {
  await operator.open('#/preferences');
  const { data } = await download(operator);
  for (let i = 0; i < 20; i++) data.profiles[`a profile with a long name ${i}.json`] = data.profiles['test-profile.json'];
  await restore(operator, data);
  await confirm(operator);
  await expect(result(operator)).toContainText('Restored the preferences');
  await restore(operator, data);
  await expect(question(operator)).toBeVisible();
  for (const [width, height] of [[360, 640], [390, 844], [844, 390], [768, 1024], [1366, 768]]) {
    await operator.page.setViewportSize({ width, height });
    for (const part of [operator.text('askTitle'), operator.text('askNo'), operator.text('askYes'), operator.text('stopBtn')]) {
      await expect.poll(() => part.evaluate(el => {
        const box = el.getBoundingClientRect();
        const middle = [box.left + box.width / 2, box.top + box.height / 2];
        return [[middle[0], box.top + 2], [middle[0], box.bottom - 2], [box.left + 2, middle[1]], [box.right - 2, middle[1]]].every(([x, y]) => el.contains(document.elementFromPoint(x, y)));
      }), `${width}x${height}`).toBe(true);
    }
    if (process.env.SHOT) await operator.page.screenshot({ path: `${process.env.SHOT}-${width}.png` });
  }
});

test(scenario('backup', 'Refuse a bad backup without changing anything'), async ({ operator }) => {
  await operator.open('#/preferences');
  await expect(operator.text('pref_PID_Kp')).toHaveValue('20');
  const { data } = await download(operator);
  data.preferences.PID_Kp = '44';
  const change = (edit: (copy: typeof data) => void) => {
    const copy = structuredClone(data);
    edit(copy);
    return copy;
  };
  const cases: [unknown, string][] = [
    ['', "isn't a backup, or it's damaged"],
    [JSON.stringify(data).slice(0, 2000), "isn't a backup, or it's damaged"],
    ['{"unit":"C"}', "It isn't a backup."],
    [change(copy => { copy.format = 2; }), 'newer version'],
    [change(copy => { delete copy.measurements.elements; }), 'Part of it is missing.'],
    [change(copy => { copy.measurements.elements = copy.measurements.elements.replace('current_3 = 0', 'current_3 = 9'); }), 'measurements in the backup are damaged'],
    [change(copy => { copy.preferences.MAX_Temperature = '5000'; }), '"Highest furnace temperature allowed"'],
    [change(copy => { copy.profiles['bad.json'] = { unit: 'C', segments: [] }; }), 'Profile bad: '],
    [change(copy => { copy.profiles['../bad.json'] = copy.profiles['test-profile.json']; }), "can't be used as a profile's name"],
    [change(copy => { for (let i = 0; i < 32; i++) copy.profiles[`extra ${i}.json`] = copy.profiles['test-profile.json']; }), 'only room for 32'],
  ];
  for (const [content, message] of cases) {
    await restore(operator, content);
    await expect(result(operator)).toContainText("backup.json wasn't restored, and nothing has changed.");
    await expect(result(operator)).toContainText(message);
    await expect(question(operator)).toBeHidden();
  }
  const after = (await download(operator)).data;
  expect({ ...after, created: '' }).toEqual({ ...data, preferences: { ...data.preferences, PID_Kp: '20' }, created: '' });
});

test(scenario('backup', 'Refuse to restore while heating'), async ({ operator, sim, page }) => {
  await operator.open('#/preferences');
  const { data } = await download(operator);
  // Heating starts from another browser while the question is open
  await restore(operator, data);
  await expect(question(operator)).toBeVisible();
  const other = new Operator(await page.context().newPage(), sim);
  await other.open();
  await other.run();
  await confirm(operator);
  await expect(result(operator)).toContainText("wasn't restored, and nothing has changed. The furnace is heating. Press Stop first.");
  await restore(operator, data);
  await expect(question(operator)).toBeHidden();
  await expect(result(operator)).toContainText("wasn't restored, and nothing has changed. The furnace is heating. Press Stop first.");
  await expect(operator.badge).toHaveText('Running');
});
