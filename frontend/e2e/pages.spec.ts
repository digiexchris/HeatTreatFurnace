import { readFileSync } from 'node:fs';
import { expect, scenario, test } from './furnace';

const PROFILE = 'test-profile.json';

test(scenario('navigation', 'Navigate via hash routes'), async ({ operator }) => {
  await operator.open('');
  await expect(operator.page).toHaveURL(/#\/$/);
  for (const view of ['profiles', 'logs', 'preferences', 'system', 'about', 'editor', 'dashboard']) {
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
  await expect(row).toContainText('200.0°C');
  await expect(row).toContainText(/\d+ min/);
  await expect(row).toContainText('Not run yet');
  await expect(row.locator('button')).toHaveText(['Load', 'Edit', 'Download', 'Delete', 'Preview']);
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
  await expect.poll(() => operator.dialogs).toEqual(['Not connected to the furnace. Wait for it to reconnect, or press Connect.']);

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
