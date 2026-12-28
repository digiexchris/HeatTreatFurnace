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
  await expect(row.locator('button')).toHaveText(['Load', 'Edit', 'Download', 'Preview', 'Delete']);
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
  const question = `Delete ${PROFILE.replace('.json', '')}?`;
  await row.getByText('Delete').click();
  await expect(operator.page.locator('#askNo')).toBeFocused();
  await operator.answer(question, 'Cancel');
  await row.getByText('Delete').click();
  await operator.page.keyboard.press('Escape');
  await expect(operator.text('ask')).toBeHidden();
  await expect(row).toBeVisible();
  expect(sim.hasProfile(PROFILE)).toBe(true);
  await row.getByText('Delete').click();
  // Stop is never covered by a question
  await operator.text('stopBtn').click({ trial: true });
  await operator.answer(question, 'Delete');
  await expect(row).toHaveCount(0);
  expect(sim.hasProfile(PROFILE)).toBe(false);
});

test(scenario('logs', 'No logs available'), async ({ operator }) => {
  await operator.open('#/logs');
  await expect(operator.text('logsTableBody')).toContainText('No logs yet');
});

test(scenario('about', 'View about page content'), async ({ operator }) => {
  await operator.open('#/about');
  const about = operator.text('view-about');
  await expect(about).toContainText('furnace, kiln, or oven');
  await expect(about.getByRole('link', { name: 'User guide' })).toHaveAttribute('href', 'https://github.com/digiexchris/HeatTreatFurnace/wiki');
  await expect(about.getByRole('link', { name: 'Source code' })).toHaveAttribute('href', 'https://github.com/digiexchris/HeatTreatFurnace');
});

test(scenario('about', 'Version information'), async ({ operator }) => {
  await operator.open('#/about');
  await expect(operator.text('aboutVersion')).toHaveText(/^(dev-[0-9a-f]+(-modified)?|v\d+\.\d+\.\d+.*)$/);
});
