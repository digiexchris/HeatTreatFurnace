import { readFileSync } from 'node:fs';
import { expect, scenario, test } from './furnace';
import type { Operator } from './furnace';
import { getWindowRange, SETTING_GROUPS } from '../src/settings';

const SETTINGS = SETTING_GROUPS.flatMap(group => group.settings);
const FIRMWARE = readFileSync('../firmware/lib/HeatTreatFurnace/Settings/Preferences.cpp', 'utf8');

const status = (operator: Operator) => operator.text('prefsStatus');
const problem = (operator: Operator, name: string) => operator.text(`problem_${name}`);
const save = (operator: Operator) => operator.button('Save Preferences').click();

test(scenario('preferences', 'Every preference has a plain name, a unit, and an explanation'), async ({ operator }) => {
  await operator.open('#/preferences');
  await expect(operator.page.locator('.pref')).toHaveCount(SETTINGS.length);
  await expect(operator.page.locator('.pref-group h2')).toHaveText(SETTING_GROUPS.map(group => group.title));
  for (const name of await operator.page.locator('.pref-name').allTextContents()) expect(name).not.toMatch(/_|^$/);
  for (const { name, kind } of SETTINGS) {
    const input = operator.text(`pref_${name}`);
    await expect(operator.text(`help_${name}`)).toContainText(`Setting name: ${name}`);
    if (kind === 'switch') await expect(input).toHaveRole('switch');
    if (kind === 'choice') await expect(input).toHaveRole('combobox');
  }
  await expect(operator.text('pref_PID_Window')).toHaveValue('0.1');
  await expect(operator.text('pref_Sensor_Stale_Time')).toHaveValue('2');
  await expect(operator.text('help_Lid_Open_Limit')).toContainText('Enter from 1 to 120.');

  const help = operator.text('help_MAX31855_Error_Grace_Count');
  const button = operator.page.getByRole('button', { name: 'About: Bad temperature readings that make a fault' });
  await expect(help).toBeHidden();
  await button.focus();
  await operator.page.keyboard.press('Enter');
  await expect(help).toBeVisible();
  await expect(help).toContainText('usually electrical noise');
  await operator.page.keyboard.press('Enter');
  await expect(help).toBeHidden();
  await button.hover();
  await expect(help).toBeVisible();
});

test(scenario('preferences', 'The page and the furnace agree on the limits'), () => {
  const constants: Record<string, number> = { NO_LIMIT: 1e9, MAX_TEXT: 64, 'Furnace::MIN_WAIT_WITHIN': 3 };
  const toNumber = (text: string) => constants[text] ?? parseFloat(text);
  const definitions = [...FIRMWARE.matchAll(/^ {12}\{"(\w+)", "([^"]*)", ([^,]+), ([^,]+), Kind::(\w+), \w+\},$/gm)]
    .map(([, name, , min, max, kind]) => ({ name, min: toNumber(min), max: toNumber(max), kind }));
  expect(definitions.map(({ name }) => name).sort()).toEqual(SETTINGS.map(({ name }) => name).sort());
  for (const { name, min, max, kind } of definitions) {
    const setting = SETTINGS.find(other => other.name === name)!;
    expect({ name, min: setting.min ?? 0, max: setting.max }).toEqual({ name, min, max });
    const isText = setting.kind === 'text' || setting.kind === 'password';
    const expected = isText ? (setting.kind === 'password' ? 'Secret' : 'Text')
      : setting.isWhole ? 'Whole' : setting.zeroIsOff ? 'RealOrOff' : setting.canBeEmpty ? 'OptionalReal' : 'Real';
    expect({ name, kind: expected }).toEqual({ name, kind });
  }
});

test(scenario('preferences', 'Edit a preference value'), async ({ operator }) => {
  await operator.open('#/preferences');
  const gain = operator.text('pref_PID_Kp');
  await gain.fill('25');
  await expect(operator.text('prefsCount')).toHaveText('1 unsaved change');
  await expect(operator.page.locator('.pref.changed .pref-name')).toHaveText('Proportional gain (Kp)');
  await operator.text('pref_Lid_Switch_Fitted').uncheck();
  await operator.text('pref_PID_Window').fill('0.25');
  await save(operator);
  await expect(status(operator)).toHaveText('Preferences saved.');
  await expect(operator.page.locator('.pref.changed')).toHaveCount(0);
  await operator.page.reload();
  await expect(gain).toHaveValue('25');
  await expect(operator.text('pref_Lid_Switch_Fitted')).not.toBeChecked();
  await expect(operator.text('pref_PID_Window')).toHaveValue('0.25');
  expect(operator.dialogs).toEqual([]);
});

test(scenario('preferences', 'Only what I changed is saved'), async ({ operator, context }) => {
  await operator.open('#/preferences');
  await expect(operator.text('pref_PID_Ki')).toHaveValue('0.2');
  const other = await context.newPage();
  await other.goto(operator.page.url());
  await other.locator('#pref_PID_Ki').fill('0.3');
  await other.getByRole('button', { name: 'Save Preferences' }).click();
  await expect(other.locator('#prefsStatus')).toHaveText('Preferences saved.');
  await operator.text('pref_PID_Kp').fill('25');
  await save(operator);
  await expect(status(operator)).toHaveText('Preferences saved.');
  await operator.page.reload();
  await expect(operator.text('pref_PID_Ki')).toHaveValue('0.3');
  await expect(operator.text('pref_PID_Kp')).toHaveValue('25');
});

test(scenario('preferences', 'Discard changes'), async ({ operator }) => {
  await operator.open('#/preferences');
  await operator.text('pref_PID_Kp').fill('25');
  await operator.text('pref_Equipment_Type').selectOption('Oven');
  await expect(operator.text('prefsCount')).toHaveText('2 unsaved changes');
  await operator.go('#/');
  await operator.go('#/preferences');
  await expect(operator.text('prefsCount')).toHaveText('2 unsaved changes');
  await operator.button('Discard Changes').click();
  await expect(operator.text('pref_PID_Kp')).toHaveValue('20');
  await expect(operator.text('pref_Equipment_Type')).toHaveValue('0');
  await expect(operator.button('Discard Changes')).toBeDisabled();
});

test(scenario('preferences', "A wrong value is explained before it's sent"), async ({ operator }) => {
  await operator.open('#/preferences');
  for (const [name, typed, answer] of [
    ['MAX_Temperature', '5000', 'Enter a number from 50 to 1200°C.'],
    ['LOG_Window', '2.5', 'Enter a whole number from 0 to 3600.'],
    ['Profile_Wait', '2', 'Enter a number from 3 to 500°C, or 0 for off.'],
    ['PID_Window', '0', 'Enter a number from 0.001 to 3600.'],
    ['PID_Kd', '-1', 'Enter a number, 0 or more.'],
    ['Supply_Voltage', '240V', 'Enter a number from 1 to 500, or leave it empty.'],
    ['WiFi_SSID', 'é'.repeat(17), 'Too long. The most is 32 characters.'],
  ]) {
    await operator.text(`pref_${name}`).fill(typed);
    await expect(problem(operator, name)).toHaveText(answer);
  }
  await save(operator);
  await expect(status(operator)).toHaveText('Not saved. 7 settings need correcting.');
  await expect(operator.text('pref_Supply_Voltage')).toBeFocused();
  await operator.button('Discard Changes').click();
  await expect(operator.page.locator('.problem:not(:empty)')).toHaveCount(0);

  await operator.text('pref_Current_Min').fill('70');
  await save(operator);
  await expect(status(operator)).toHaveText('Not saved. "Lowest current while the heat is on, in amps" must be below "Highest current while the heat is on, in amps"');
});

test(scenario('preferences', 'Preferences in °F'), async ({ operator }) => {
  await operator.open('#/preferences');
  const highest = operator.text('pref_MAX_Temperature');
  await expect(highest).toHaveValue('1200');
  await operator.text('unitF').click();
  await expect(highest).toHaveValue('2192');
  await expect(operator.text('pref_MIN_Temperature')).toHaveValue('14');
  await expect(operator.text('pref_Profile_Wait')).toHaveValue('45');
  await expect(operator.page.getByLabel('Highest furnace temperature allowed, °F', { exact: true })).toBeVisible();
  await expect(operator.text('pref_PID_Kp')).toHaveValue('20');
  await highest.fill('2193');
  await expect(problem(operator, 'MAX_Temperature')).toHaveText('Enter a number from 122 to 2192°F.');
  await highest.fill('2000');
  await operator.text('unitC').click();
  await expect(highest).toHaveValue('1093.33');
  await operator.text('unitF').click();
  await expect(operator.page.locator('.pref.changed')).toHaveCount(1);
  await highest.fill('2000');
  await save(operator);
  await expect(status(operator)).toHaveText('Preferences saved.');
  const config = (await download(operator)).text;
  expect(config).toContain('MAX_Temperature = 1093.333\n');
  expect(config).toContain('Profile_Wait = 25\n');
  for (const unit of ['unitC', 'unitF', 'unitC', 'unitF']) await operator.text(unit).click();
  await expect(highest).toHaveValue('2000');
  await expect(operator.page.locator('.pref.changed')).toHaveCount(0);
});

test(scenario('preferences', 'The PID window is recommended, not enforced'), async ({ operator }) => {
  expect(getWindowRange(0)).toEqual({ min: 50, max: 1000 });
  expect(getWindowRange(20)).toEqual({ min: 100, max: 1000 });
  expect(getWindowRange(300)).toEqual({ min: 1500, max: 1500 });

  await operator.open('#/preferences');
  const advice = operator.text('windowAdvice');
  const warning = operator.text('windowWarning');
  const windowInput = operator.text('pref_PID_Window');
  await expect(advice).toHaveText('Recommended for your SSR: 0.1 to 1 seconds.');
  await expect(warning).toBeHidden();
  await windowInput.fill('0.05');
  await expect(warning).toContainText('Shorter than recommended');
  await windowInput.fill('60');
  await expect(warning).toContainText('Longer than recommended');
  await save(operator);
  await expect(status(operator)).toHaveText('Preferences saved.');
  await operator.page.reload();
  await expect(warning).toContainText('Longer than recommended');
  await windowInput.fill('1.5');
  await operator.text('pref_SSR_Switch_Time').fill('300');
  await expect(advice).toHaveText('Recommended for your SSR: 1.5 seconds.');
  await expect(warning).toBeHidden();
});

test(scenario('preferences', 'Toggle password visibility'), async ({ operator }) => {
  await operator.open('#/preferences');
  const password = operator.text('pref_WiFi_Password');
  await password.fill('secret');
  const show = operator.page.getByRole('button', { name: 'Show Wi-Fi password' });
  await expect(password).toHaveAttribute('type', 'password');
  await show.click();
  await expect(password).toHaveAttribute('type', 'text');
  await show.click();
  await expect(password).toHaveAttribute('type', 'password');
  await save(operator);
  await expect(status(operator)).toHaveText('Preferences saved.');
  await expect(password).toHaveValue('');
});

async function download(operator: Operator) {
  const [file] = await Promise.all([operator.page.waitForEvent('download'), operator.button('Download Preferences').click()]);
  return { name: file.suggestedFilename(), text: readFileSync(await file.path(), 'utf8') };
}

const upload = (operator: Operator, text: string) =>
  operator.text('prefsUpload').setInputFiles({ name: 'backup.conf', mimeType: 'text/plain', buffer: Buffer.from(text) });
const result = (operator: Operator) => operator.text('backupResult');

test(scenario('preferences', 'Back up the preferences'), async ({ operator }) => {
  await operator.open('#/preferences');
  await expect(operator.text('pref_PID_Kp')).toBeVisible();
  const { name, text } = await download(operator);
  expect(name).toMatch(/^preferences-\d{4}-\d\d-\d\d\.conf$/);
  expect(text).toContain('MAX_Temperature = 1200');
  expect(text).not.toContain('Password');
});

test(scenario('preferences', 'Put the preferences back from a backup'), async ({ operator }) => {
  await operator.open('#/preferences');
  await expect(operator.text('pref_PID_Kp')).toBeVisible();
  const { text } = await download(operator);

  // Different values for as many as possible, to check the longest message too
  const other: Record<string, string> = { MAX_Temperature: '1093.333', PID_Kp: '33', WiFi_SSID: 'a = b', Equipment_Type: '1', Lid_Switch_Fitted: '0', Supply_Voltage: '240' };
  await upload(operator, `\uFEFF# Edited by hand\r\n${Object.entries(other).map(([key, value]) => `${key} = ${value}\r\n`).join('')}WiFi_Password = secret\r\n`);
  await expect(result(operator)).toContainText('7 settings marked "Changed"');
  await save(operator);
  await expect(status(operator)).toHaveText('Preferences saved.');
  const changed = (await download(operator)).text;
  for (const [key, value] of Object.entries(other)) expect(changed).toContain(`${key} = ${value}\n`);

  // In the other unit, which must not round anything
  await operator.text('unitF').click();
  await upload(operator, text);
  await operator.text('unitC').click();
  await expect(result(operator)).toContainText('not saved yet. Check the 6 settings');
  await expect(operator.text('prefsCount')).toHaveText('6 unsaved changes');
  expect((await download(operator)).text).toBe(changed);
  await save(operator);
  await expect(status(operator)).toHaveText('Preferences saved.');
  await operator.page.reload();
  await expect(operator.text('pref_PID_Kp')).toBeVisible();
  expect((await download(operator)).text).toBe(text);
  await upload(operator, text);
  await expect(result(operator)).toContainText("There's nothing to save.");
  await upload(operator, text.replace(/PID_Kp = .*\n/, ''));
  await expect(result(operator)).toContainText('Not in the file, so left as they are: Proportional gain (Kp).');
});

test(scenario('preferences', "Upload a file that doesn't fit"), async ({ operator }) => {
  await operator.open('#/preferences');
  await expect(operator.text('pref_PID_Kp')).toBeVisible();
  for (const text of ['', '{"unit":"C"}', 'x'.repeat(70000)]) {
    await upload(operator, text);
    await expect(result(operator)).toHaveText("backup.conf wasn't uploaded. It has no preferences in it.");
  }
  await expect(operator.text('prefsCount')).toHaveText('');

  await upload(operator, 'MAX_Temperature = 5000\nPID_Ki = lots\nEquipment_Type = 9\nOld_Setting = 1\n');
  await expect(result(operator)).toContainText('2 need correcting first.');
  await expect(result(operator)).toContainText(/\d\d settings aren't in the file/);
  await expect(result(operator)).toContainText('Old_Setting, Equipment_Type.');
  await expect(problem(operator, 'MAX_Temperature')).toContainText('to 1200°C.');
  await expect(problem(operator, 'PID_Ki')).toContainText('Enter a number');
  await save(operator);
  await expect(status(operator)).toHaveText('Not saved. 2 settings need correcting.');
  await operator.button('Discard Changes').click();
  await expect(operator.text('prefsCount')).toHaveText('');
  await expect(result(operator)).toHaveText('');
});

test(scenario('preferences', 'Handle save error'), async ({ operator, sim }) => {
  await operator.open('#/preferences');
  await operator.text('pref_PID_Kp').fill('33');
  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...');
  await save(operator);
  await expect(status(operator)).toHaveText('Not connected to the furnace. Wait for it to reconnect, or press Connect.');

  await sim.start();
  await operator.expectLive();
  await expect(operator.text('pref_PID_Kp')).toHaveValue('33');
});

test(scenario('preferences', "Control settings can't change while heating"), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.go('#/preferences');
  await operator.text('pref_PID_Kp').fill('25');
  await save(operator);
  await expect(status(operator)).toHaveText('Not saved. The furnace is heating. Press Stop first.');
  await expect(operator.badge).toHaveText('Running');
});
