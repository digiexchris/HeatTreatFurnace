import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { checkLimits, parseProfile, writeProfile } from '../src/profile';
import { expect, scenario, test } from './furnace';
import type { Operator } from './furnace';

const PROFILE = 'test-profile.json';
const FILES = join(dirname(fileURLToPath(import.meta.url)), '../../testdata/profiles');
const EXPECTED = readFileSync(join(FILES, 'expected.txt'), 'utf8').trim().split('\n').map(line => line.split('\t') as [string, string]);

async function edit(operator: Operator, name = PROFILE) {
  await operator.open('#/profiles');
  await operator.row('profilesTableBody', name).getByText('Edit').click();
  await expect(operator.text('view-editor')).toBeVisible();
}

const save = (operator: Operator) => operator.text('editorSave');
const upload = (operator: Operator, file: string | { name: string; mimeType: string; buffer: Buffer }) =>
  operator.text('profileUpload').setInputFiles(file);

test('good and bad files give the same answers as in the firmware', () => {
  expect(EXPECTED.length).toBeGreaterThan(40);
  for (const [name, answer] of EXPECTED) {
    let actual: string;
    try {
      const profile = parseProfile(readFileSync(join(FILES, name), 'utf8'));
      checkLimits(profile, { min: 20, max: 1200 });
      actual = ['ok', profile.startTemp, profile.waitWithin ?? '-', ...profile.steps.map(step => step.target)].join(' ');
      // What the editor writes means the same
      expect(parseProfile(writeProfile(profile)), name).toEqual(profile);
    } catch (err) {
      actual = (err as Error).message;
    }
    expect(actual, name).toBe(answer);
  }
});

test(scenario('editor', 'Navigate to editor from Profiles page'), async ({ operator }) => {
  await edit(operator);
  await expect(operator.page).toHaveURL(/#\/editor$/);
  await expect(operator.text('editorTitle')).toHaveText('Edit test-profile');
  await expect(operator.text('editorName')).toHaveValue('test-profile');
  await expect(operator.text('editorDescription')).toHaveValue(/simple test/);
  await expect(operator.text('editorStart')).toHaveValue('20');
  await expect(operator.text('step1_target')).toHaveValue('200');
  await expect(operator.text('step1_ramp_minutes')).toHaveValue('10');
  await expect(operator.text('step1_note')).toHaveText('Heats from 100°C at 10°C per minute');
  await expect(operator.page.getByRole('slider', { name: /^Step/ })).toHaveCount(4);
  await expect(operator.text('editorSummary')).toHaveText('18 min, up to 200°C');
});

test(scenario('editor', 'Create a new profile'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  await operator.button('New Profile').click();
  await expect(operator.text('step0_target')).toHaveValue('500');
  await expect(operator.text('step1_target')).toHaveCount(0);
  await expect(save(operator)).toBeDisabled();
  await operator.text('editorName').fill('../x');
  await expect(operator.text('editorNameNote')).toContainText('Use up to 59 letters');
  await expect(save(operator)).toBeDisabled();
  await operator.text('editorName').fill('My profile.json');
  await save(operator).click();
  await expect(operator.row('profilesTableBody', 'My profile.json')).toBeVisible();
  expect(JSON.parse(sim.profile('My profile.json'))).toEqual({
    description: '', unit: 'C', start_temp: 20,
    segments: [{ target: 500, ramp_time: { hours: 1, minutes: 0, seconds: 0 }, dwell_time: { hours: 0, minutes: 30, seconds: 0 } }],
  });
});

test(scenario('editor', 'Save changes to a profile'), async ({ operator, sim }) => {
  await edit(operator);
  await operator.text('step0_target').fill('90.5');
  await operator.text('step0_dwell_hours').fill('2');
  await operator.text('editorDescription').fill('Two\nlines');
  await save(operator).click();
  await expect(operator.text('view-profiles')).toBeVisible();
  const saved = JSON.parse(sim.profile(PROFILE));
  expect(saved.description).toBe('Two\nlines');
  expect(saved.segments[0]).toMatchObject({ target: 90.5, dwell_time: { hours: 2, minutes: 1, seconds: 0 } });
  expect(saved.segments[1].target).toBe(200);
  expect(operator.dialogs).toEqual([]);
});

test(scenario('editor', 'Add, remove, and reorder steps'), async ({ operator }) => {
  await edit(operator);
  await operator.button('Add Step').click();
  await expect(operator.text('step2_target')).toBeFocused();
  await operator.text('step2_target').fill('150');
  await operator.page.getByLabel('Move step 3 up').click();
  await expect(operator.text('step1_target')).toHaveValue('150');
  await expect(operator.text('step2_target')).toHaveValue('200');
  await expect(operator.page.getByLabel('Move step 2 up')).toBeFocused();
  await expect(operator.page.getByLabel('Move step 3 down')).toBeDisabled();
  await operator.page.getByLabel('Remove step 1').click();
  await expect(operator.page.getByRole('slider', { name: /^Step/ })).toHaveCount(4);
  await expect(operator.text('step0_note')).toHaveText('Heats from 20°C at 2.2°C per minute');
  await operator.page.getByLabel('Remove step 1').click();
  await expect(operator.page.getByLabel('Remove step 1')).toBeDisabled();
});

test(scenario('editor', 'Mistakes are explained beside the box'), async ({ operator }) => {
  await edit(operator);
  for (const [id, value, note, text] of [
    ['step1_target', '1201', 'step1_note', 'Enter a temperature from 20 to 1200°C.'],
    ['step1_target', 'hot', 'step1_note', 'Enter a temperature from 20 to 1200°C.'],
    ['step0_ramp_minutes', '-9', 'step0_note', 'Enter times in whole numbers, up to 1000 hours.'],
    ['step0_ramp_hours', '1000', 'step0_note', 'Enter times in whole numbers, up to 1000 hours.'],
    ['step0_dwell_minutes', '1.5', 'step0_note', 'Enter times in whole numbers, up to 1000 hours.'],
    ['editorStart', '', 'editorStartNote', 'Enter a temperature from 20 to 1200°C.'],
  ]) {
    const box = operator.text(id);
    const good = await box.inputValue();
    await box.fill(value);
    await expect(operator.text(note)).toHaveText(text);
    await expect(save(operator)).toBeDisabled();
    await box.fill(good);
    await expect(operator.text(note)).not.toHaveText(text);
    await expect(save(operator)).toBeEnabled();
  }
});

/** Drag a point by this many pixels */
async function drag(operator: Operator, name: string, dx: number, dy: number) {
  const box = await operator.page.getByRole('slider', { name }).boundingBox();
  if (!box) throw new Error('The point is not on screen');
  const [x, y] = [box.x + box.width / 2, box.y + box.height / 2];
  await operator.page.mouse.move(x, y);
  await operator.page.mouse.down();
  await operator.page.mouse.move(x + dx, y + dy, { steps: 5 });
  await operator.page.mouse.up();
}

test(scenario('editor', 'Drag a point on the graph'), async ({ operator }) => {
  await edit(operator);
  const total = operator.text('editorSummary');
  await drag(operator, 'Step 2, end of ramp', -30, -20);
  const target = Number(await operator.text('step1_target').inputValue());
  expect(target).toBeGreaterThan(200);
  expect(target % 5).toBe(0);
  const ramp = Number(await operator.text('step1_ramp_minutes').inputValue());
  expect(ramp).toBeLessThan(10);
  // The end of its dwell hasn't moved, and neither has step 1
  await expect(operator.text('step1_dwell_minutes')).toHaveValue(String(12 - ramp));
  await expect(total).toContainText('18 min');
  await expect(operator.text('step0_target')).toHaveValue('100');

  await drag(operator, 'Step 1, end of dwell', 900, 0);
  await expect(operator.text('step1_ramp_minutes')).toHaveValue('0');
  await expect(total).toContainText('18 min');
  await drag(operator, 'Step 1, end of ramp', 0, 900);
  await expect(operator.text('step0_target')).toHaveValue('20');
  await drag(operator, 'Step 1, end of ramp', 0, -900);
  await expect(operator.text('step0_target')).toHaveValue(/^\d+$/);
  expect(Number(await operator.text('step0_target').inputValue())).toBeLessThanOrEqual(1200);
  await expect(save(operator)).toBeEnabled();
});

test(scenario('editor', 'Move a point with the keyboard'), async ({ operator }) => {
  await edit(operator);
  const point = operator.page.getByRole('slider', { name: 'Step 2, end of dwell' });
  await point.focus();
  await operator.page.keyboard.press('ArrowUp');
  await operator.page.keyboard.press('ArrowRight');
  await expect(point).toBeFocused();
  await expect(operator.text('step1_target')).toHaveValue('205');
  await expect(operator.text('step1_dwell_minutes')).toHaveValue('7');
  await expect(point).toHaveAttribute('aria-valuetext', '205°C at 23 min');
});

test(scenario('editor', 'Edit a profile in °F'), async ({ operator, sim }) => {
  await edit(operator);
  await operator.text('editorUnitF').click();
  await expect(operator.text('step1_target')).toHaveValue('392');
  await expect(operator.text('editorStart')).toHaveValue('68');
  await expect(operator.text('step1_note')).toHaveText('Heats from 212°F at 18°F per minute');
  await expect(operator.text('editorDefaultWaitText')).toContainText('now 45°F');
  await operator.text('step0_target').fill('2193');
  await expect(operator.text('step0_note')).toHaveText('Enter a temperature from 68 to 2192°F.');
  await operator.text('step0_target').fill('1000');
  await save(operator).click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(JSON.parse(sim.profile(PROFILE))).toMatchObject({ unit: 'F', start_temp: 68, segments: [{ target: 1000 }, { target: 392 }] });
  await operator.go('#/');
  await operator.load();
});

test(scenario('editor', 'A profile can have its own wait setting'), async ({ operator, sim }) => {
  await edit(operator);
  await expect(operator.text('editorWait')).toBeHidden();
  await operator.text('editorDefaultWait').uncheck();
  await operator.text('editorWait').fill('2');
  await expect(operator.text('editorWaitNote')).toHaveText('Enter 3 or more, or 0 to never wait.');
  await expect(save(operator)).toBeDisabled();
  await operator.text('editorWait').fill('0');
  await expect(operator.text('editorWaitNote')).toContainText('Never waits.');
  await operator.text('editorWait').fill('10');
  await save(operator).click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(JSON.parse(sim.profile(PROFILE)).wait_within).toBe(10);
  await edit(operator);
  await expect(operator.text('editorWait')).toHaveValue('10');
  await operator.text('editorDefaultWait').check();
  await save(operator).click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(sim.profile(PROFILE)).not.toContain('wait_within');
});

test(scenario('editor', 'Explain the start temperature'), async ({ operator }) => {
  await edit(operator);
  await expect(operator.text('editorStartHelp')).toBeHidden();
  await operator.page.getByLabel('About the start temperature').click();
  await expect(operator.text('editorStartHelp')).toBeVisible();
  await expect(operator.text('editorStartHelp')).toContainText('greater than your highest room temperature');
});

test(scenario('editor', 'Ask before replacing another profile'), async ({ operator, sim }) => {
  await edit(operator);
  const original = sim.profile('hardening.json');
  await operator.text('editorName').fill('hardening');
  await save(operator).click();
  await expect(save(operator)).toHaveText('Replace the existing "hardening"');
  expect(sim.profile('hardening.json')).toBe(original);
  await operator.text('editorName').fill('normalize');
  await expect(save(operator)).toHaveText('Save Profile');
  await operator.text('editorName').fill('hardening');
  await save(operator).click();
  await save(operator).click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(sim.profile('hardening.json')).toContain('simple test');
});

test(scenario('editor', 'Saving under a new name keeps the original'), async ({ operator, sim }) => {
  await edit(operator);
  await operator.text('editorName').fill('copy');
  await expect(operator.text('editorNameNote')).toHaveText('Saves a new profile. test-profile stays as it is.');
  await save(operator).click();
  await expect(operator.row('profilesTableBody', 'copy.json')).toBeVisible();
  expect(sim.hasProfile(PROFILE)).toBe(true);
});

test(scenario('editor', 'Upload a profile'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  await upload(operator, join(FILES, 'good-fahrenheit.json'));
  await expect(operator.text('editorTitle')).toHaveText('Check the uploaded profile');
  await expect(operator.text('editorName')).toHaveValue('good-fahrenheit');
  await expect(operator.text('step1_target')).toHaveValue('2192');
  await expect(operator.text('editorWait')).toHaveValue('18');
  expect(sim.hasProfile('good-fahrenheit.json')).toBe(false);
  await save(operator).click();
  await expect(operator.row('profilesTableBody', 'good-fahrenheit.json')).toBeVisible();
});

test(scenario('editor', 'Refuse a bad upload with the exact problem'), async ({ operator }) => {
  await operator.open('#/profiles');
  const problem = operator.text('profilesError');
  for (const [name, answer] of EXPECTED.filter(([, text]) => !text.startsWith('ok')).slice(0, 12)) {
    await upload(operator, join(FILES, name));
    await expect(problem).toContainText(`${name} wasn't uploaded`);
    await expect(problem).toContainText(answer);
  }
  await expect(problem.getByRole('link')).toHaveText('Profile file format');
  // My own limits, not the usual ones
  await operator.setPreference('MAX_Temperature', '1000');
  await operator.go('#/profiles');
  await upload(operator, join(FILES, 'good-32-steps.json'));
  await expect(operator.text('view-editor')).toBeVisible();
  await operator.go('#/profiles');
  await upload(operator, { name: 'hot.json', mimeType: 'application/json', buffer: Buffer.from('{"unit":"C","segments":[{"target":1001,"ramp_time":{},"dwell_time":{}}]}') });
  await expect(problem).toContainText('Step 1 has a target of 1001°C. Your limits are 20 to 1000°C');
});

test(scenario('editor', 'Download a profile'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  const [download] = await Promise.all([
    operator.page.waitForEvent('download'), operator.row('profilesTableBody', PROFILE).getByText('Download').click(),
  ]);
  expect(download.suggestedFilename()).toBe(PROFILE);
  expect(readFileSync(await download.path(), 'utf8')).toBe(sim.profile(PROFILE));
});

test(scenario('editor', 'Saving without a connection keeps the changes'), async ({ operator, sim }) => {
  await edit(operator);
  await operator.text('step0_target').fill('90');
  await sim.kill();
  await expect(operator.connection).not.toHaveText('Connected');
  await save(operator).click();
  await expect(operator.text('editorError')).toHaveText("The profile wasn't saved. Not connected to the furnace.");
  await sim.start();
  await operator.expectLive();
  await expect(operator.text('step0_target')).toHaveValue('90');
  await save(operator).click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(sim.profile(PROFILE)).toContain('90');
});

test(scenario('editor', 'Cancel editing without changes'), async ({ operator }) => {
  await edit(operator);
  await operator.button('Discard Changes').click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(operator.dialogs).toEqual([]);
});

test(scenario('editor', 'Keep editing after cancel prompt'), async ({ operator }) => {
  await edit(operator);
  await operator.text('step0_target').fill('90');
  await operator.text('view-editor').getByText('Discard Changes').click();
  await operator.answer('Discard your changes?', 'Cancel');
  await expect(operator.text('view-editor')).toBeVisible();
  await expect(operator.text('step0_target')).toHaveValue('90');
  await operator.text('view-editor').getByText('Discard Changes').click();
  await operator.answer('Discard your changes?', 'Discard Changes');
  await expect(operator.text('view-profiles')).toBeVisible();
});
