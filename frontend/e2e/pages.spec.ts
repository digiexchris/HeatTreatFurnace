import { readFileSync } from 'node:fs';
import { expect, scenario, test } from './furnace';

const PROFILE = 'test-profile.json';

test(scenario('navigation', 'Navigate via hash routes'), async ({ operator }) => {
  await operator.open('');
  await expect(operator.page).toHaveURL(/#\/$/);
  for (const view of ['profiles', 'logs', 'preferences', 'debug', 'about', 'editor', 'dashboard']) {
    await operator.go(view === 'dashboard' ? '#/' : `#/${view}`);
    await expect(operator.text(`view-${view}`)).toBeVisible();
    await expect(operator.page.locator('.view.active')).toHaveCount(1);
    await expect(operator.page.locator('.nav-item.active')).toHaveAttribute('data-view', view === 'editor' ? 'profiles' : view);
  }
});

test(scenario('navigation', 'Invalid hash route'), async ({ operator }) => {
  await operator.open('#/invalid');
  await expect(operator.text('view-dashboard')).toBeVisible();
  await expect(operator.page).toHaveURL(/#\/$/);
});

test(scenario('profiles-page', 'View list of profiles'), async ({ operator }) => {
  await operator.open('#/profiles');
  const row = operator.row('profilesTableBody', PROFILE);
  await expect(row).toContainText(/\d+ B/);
  await expect(row).toContainText('Not run yet');
  await expect(row.locator('button')).toHaveText(['Load', 'Edit', 'Delete', 'Preview']);
});

test(scenario('profiles-page', 'Toggle preview off'), async ({ operator }) => {
  await operator.open('#/profiles');
  const preview = operator.page.locator(`[data-preview="${PROFILE}"]`);
  const toggle = operator.row('profilesTableBody', PROFILE).getByText('Preview');
  await toggle.click();
  await expect(preview.locator('canvas')).toBeVisible();
  await toggle.click();
  await expect(preview).toBeHidden();
});

test(scenario('profiles-page', 'Delete a profile'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  const row = operator.row('profilesTableBody', PROFILE);
  operator.answer = { accept: false };
  await row.getByText('Delete').click();
  await expect(row).toBeVisible();
  operator.answer = { accept: true };
  await row.getByText('Delete').click();
  await expect(row).toHaveCount(0);
  expect(operator.dialogs).toHaveLength(2);
  expect(sim.hasProfile(PROFILE)).toBe(false);
});

test(scenario('editor', 'Create a new profile'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  operator.answer = { accept: true, text: 'my_profile.json' };
  await operator.button('New Profile').click();
  await expect(operator.text('view-editor')).toBeVisible();
  await expect(operator.text('editorContent')).toHaveValue(/"segments"/);
  await operator.button('Save').click();
  await expect(operator.row('profilesTableBody', 'my_profile.json')).toBeVisible();
  expect(JSON.parse(sim.profile('my_profile.json')).segments).toHaveLength(1);
});

test(scenario('editor', 'Save changes to a profile'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  await operator.row('profilesTableBody', PROFILE).getByText('Edit').click();
  const editor = operator.text('editorContent');
  await expect(editor).toHaveValue(/simple test/);
  await editor.fill('{"segments":[{"target":90,"ramp_time":{"minutes":9},"dwell_time":{"minutes":1}}]}');
  await operator.button('Save').click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(sim.profile(PROFILE)).toContain('90');
});

test(scenario('editor', 'Refuse a profile with a mistake in it'), async ({ operator, sim }) => {
  await operator.open('#/profiles');
  await operator.row('profilesTableBody', PROFILE).getByText('Edit').click();
  await expect(operator.text('view-editor')).toBeVisible();
  const original = sim.profile(PROFILE);
  await operator.text('editorContent').fill('{"segments":[{"target":90,"ramp_time":{"minutes":-9},"dwell_time":{"minutes":1}}]}');
  await operator.button('Save').click();
  await expect.poll(() => operator.dialogs.at(-1) ?? '').toMatch(/Error saving: .*egment 1/);
  await expect(operator.text('view-editor')).toBeVisible();
  expect(sim.profile(PROFILE)).toBe(original);
});

test(scenario('editor', "A profile that's too hot can be saved but not loaded"), async ({ operator }) => {
  await operator.open('#/profiles');
  await operator.row('profilesTableBody', PROFILE).getByText('Edit').click();
  await expect(operator.text('view-editor')).toBeVisible();
  await operator.text('editorContent').fill('{"segments":[{"target":1250,"ramp_time":{"minutes":9},"dwell_time":{"minutes":1}}]}');
  await operator.button('Save').click();
  await operator.row('profilesTableBody', PROFILE).getByText('Load', { exact: true }).click();
  await expect(operator.commandError).not.toBeEmpty();
  await expect(operator.badge).toHaveText('Off');
});

test(scenario('editor', 'Cancel editing without changes'), async ({ operator }) => {
  await operator.open('#/profiles');
  await operator.row('profilesTableBody', PROFILE).getByText('Edit').click();
  await expect(operator.text('view-editor')).toBeVisible();
  await operator.button('Cancel').click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(operator.dialogs).toEqual([]);
});

test(scenario('editor', 'Keep editing after cancel prompt'), async ({ operator }) => {
  await operator.open('#/profiles');
  await operator.row('profilesTableBody', PROFILE).getByText('Edit').click();
  await expect(operator.text('view-editor')).toBeVisible();
  await operator.text('editorContent').fill('changed');
  operator.answer = { accept: false };
  await operator.button('Cancel').click();
  await expect(operator.text('view-editor')).toBeVisible();
  await expect(operator.text('editorContent')).toHaveValue('changed');
  operator.answer = { accept: true };
  await operator.button('Cancel').click();
  await expect(operator.text('view-profiles')).toBeVisible();
  expect(operator.dialogs).toHaveLength(2);
});

test(scenario('logs', 'No logs available'), async ({ operator }) => {
  await operator.open('#/logs');
  await expect(operator.text('logsTableBody')).toContainText('No logs yet');
});

test(scenario('preferences', 'Edit a preference value'), async ({ operator }) => {
  await operator.open('#/preferences');
  const gain = operator.text('pref_PID_Kp');
  await gain.fill('25');
  await operator.button('Save Preferences').click();
  await expect.poll(() => operator.dialogs.at(-1)).toBe('Preferences saved!');
  await operator.page.reload();
  await expect(gain).toHaveValue('25');

  await operator.text('pref_MAX_Temperature').fill('5000');
  await operator.button('Save Preferences').click();
  await expect.poll(() => operator.dialogs.at(-1)).toContain('Error');
});

test(scenario('preferences', 'Download configuration file'), async ({ operator }) => {
  await operator.open('#/preferences');
  await expect(operator.text('pref_PID_Kp')).toBeVisible();
  const [download] = await Promise.all([operator.page.waitForEvent('download'), operator.button('Download Config').click()]);
  expect(download.suggestedFilename()).toBe('config.conf');
  const text = readFileSync(await download.path(), 'utf8');
  expect(text).toContain('MAX_Temperature = 1200');
  expect(text).not.toContain('Password');
});

test(scenario('preferences', 'Handle save error'), async ({ operator, sim }) => {
  await operator.open('#/preferences');
  await operator.text('pref_PID_Kp').fill('33');
  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...');
  await operator.button('Save Preferences').click();
  await expect.poll(() => operator.dialogs).toEqual(['Not connected']);

  // What was typed survives the reconnection
  await sim.start();
  await operator.expectLive();
  await expect(operator.text('pref_PID_Kp')).toHaveValue('33');
});

test(scenario('preferences', "Control settings can't change while heating"), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.go('#/preferences');
  await operator.text('pref_PID_Kp').fill('25');
  await operator.button('Save Preferences').click();
  await expect.poll(() => operator.dialogs.at(-1)).toContain('Error');
  await expect(operator.badge).toHaveText('Running');
});
