import AxeBuilder from '@axe-core/playwright';
import { mkdirSync } from 'node:fs';
import { expect, scenario, test } from './furnace';
import type { Operator, Simulator } from './furnace';

const SIZES = [
  ['phone', 390, 844], ['phone sideways', 844, 390], ['small phone', 360, 640], ['tablet', 768, 1024],
  ['tablet sideways', 1024, 768], ['laptop', 1366, 768], ['desktop', 1920, 1080],
] as const;
const PAGES = ['profiles', 'logs', 'preferences', 'system', 'about', 'more', 'editor'];

/** Call check in every state and on every page */
async function visitAll(operator: Operator, sim: Simulator, check: (name: string) => Promise<void>) {
  await operator.open();
  await check('off');
  for (const page of PAGES) {
    await operator.go(`#/${page}`);
    await expect(operator.text(`view-${page}`)).toBeVisible();
    if (page === 'profiles') {
      await operator.row('profilesTableBody', 'test-profile.json').getByText('Preview').click();
      await expect(operator.page.locator('.profile-preview canvas:visible')).toBeVisible();
    }
    if (page === 'preferences') await operator.text('pref_PID_Window').fill('60');
    if (page === 'editor') await operator.text('editorAdd').click();
    await check(page);
  }
  await operator.go('#/preferences');
  await operator.button('Discard Changes').click();
  await operator.go('#/');
  await operator.load();
  await operator.text('jumpOpenBtn').click();
  await check('ready');
  await operator.pressOn();
  await operator.start();
  await expect(operator.text('dashPlace')).not.toHaveText('--');
  await check('running');
  await operator.setLid(true);
  await expect(operator.badge).toHaveText('Paused');
  await check('paused');
  await operator.setLid(false);
  await operator.page.click('#stopBtn');
  await expect(operator.badge).toHaveText('Stopped');
  await check('stopped');
  await operator.go('#/logs');
  await operator.button('View Chart').click();
  await expect(operator.page.locator('#logChart canvas')).toBeVisible();
  await check('log');
  await operator.go('#/profiles');
  await operator.row('profilesTableBody', 'test-profile.json').getByText('Delete').click();
  await expect(operator.text('ask')).toBeVisible();
  await check('question');
  await operator.answer('Delete test-profile?', 'Cancel');
  await operator.go('#/');
  await operator.setMode('manual');
  await check('manual');
  await operator.hold(90);
  await check('holding');
  await operator.setFault('Furnace thermocouple failed', true);
  await operator.expectFault(201);
  await check('fault');
  await sim.kill();
  await expect(operator.connection).toHaveText('Reconnecting...');
  await check('offline');
}

/** What's wrong with the layout: anything off the side, overlapping, cut off, or too small to touch */
function findProblems() {
  const problems: string[] = [];
  const name = (el: Element) => `${el.tagName.toLowerCase()}${el.id ? `#${el.id}` : ''}${typeof el.className === 'string' && el.className ? `.${el.className.replace(/ /g, '.')}` : ''} "${(el.textContent ?? '').trim().slice(0, 25)}"`;
  const isShown = (el: Element) => el.checkVisibility({ visibilityProperty: true, opacityProperty: true }) && !el.closest('.sr-only, svg, .uplot');
  const all = [...document.body.querySelectorAll('*')].filter(isShown);

  for (const el of all) {
    const { left, right, width } = el.getBoundingClientRect();
    if (width > 0 && (left < -1 || right > window.innerWidth + 1)) problems.push(`off the side: ${name(el)}`);
    const { overflowX } = getComputedStyle(el);
    if (el instanceof HTMLElement && !el.matches('input, select, textarea') && el.clientWidth > 0 && el.scrollWidth > el.clientWidth + 1 && overflowX !== 'visible') problems.push(`cut off: ${name(el)}`);
  }
  for (const el of all.filter(item => item.matches('.nav-item span, button, .big, .stop, .lid, h1, h2, dt, dd'))) {
    if (el.scrollWidth > el.clientWidth + 1 && el.clientWidth > 0) problems.push(`text doesn't fit: ${name(el)}`);
    const parent = el.closest('.nav-item');
    if (parent && el.getBoundingClientRect().width > parent.getBoundingClientRect().width) problems.push(`text doesn't fit: ${name(el)}`);
  }

  const content = document.querySelector('.content')!.getBoundingClientRect();
  const controls = all.filter(el => el.matches('button, a[href], input, select, textarea, summary')).map(el => {
    const target = el.matches('input[type=checkbox]') ? el.closest('label') ?? el : el;
    const box = target.getBoundingClientRect();
    if ((box.width < 43.5 || box.height < 43.5) && getComputedStyle(el).display !== 'inline' && !el.matches('[type=range]')) problems.push(`hard to touch, ${Math.round(box.width)}×${Math.round(box.height)}: ${name(el)}`);
    const inContent = el.closest('.content') !== null;
    return { el: target, left: box.left, right: box.right, top: inContent ? Math.max(box.top, content.top) : box.top, bottom: inContent ? Math.min(box.bottom, content.bottom) : box.bottom };
  }).filter(box => box.bottom > box.top && !box.el.closest('.prefs-bar, #jumpMenu, .menu-panel, dialog'));
  const bar = document.querySelector('.prefs-bar')?.getBoundingClientRect();
  controls.forEach((a, i) => controls.slice(i + 1).forEach(b => {
    if (a.el === b.el || a.el.contains(b.el) || b.el.contains(a.el)) return;
    const height = Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top);
    if (height > 1 && Math.min(a.right, b.right) - Math.max(a.left, b.left) > 1) problems.push(`overlap: ${name(a.el)} and ${name(b.el)}`);
  }));
  if (bar && bar.height > 0 && bar.bottom < content.bottom - 1 && bar.top > content.top + content.height / 2) problems.push('the Save bar is not at the bottom');
  const plot = document.querySelector('#chartContainer .uplot');
  if (plot && isShown(document.getElementById('chartContainer')!)) {
    const { bottom, right } = plot.getBoundingClientRect();
    const box = document.getElementById('chartContainer')!.getBoundingClientRect();
    if (bottom > box.bottom + 1 || right > box.right + 1) problems.push('the chart is bigger than its box');
    if (document.getElementById('chartLegend')!.getBoundingClientRect().top < bottom - 1) problems.push('the legend covers the chart');
  }
  return [...new Set(problems)];
}

for (const [name, width, height] of SIZES) {
  test(`${scenario('layout', 'Every page fits every screen')} (${name})`, async ({ operator, sim, browserName }) => {
    test.setTimeout(120000);
    const { page } = operator;
    const folder = `../build/screenshots/${browserName}-${name.replace(' ', '-')}`;
    mkdirSync(folder, { recursive: true });
    await page.setViewportSize({ width, height });
    await visitAll(operator, sim, async state => {
      await page.waitForTimeout(150); // The chart follows the size of its box
      await page.screenshot({ path: `${folder}/${state}.png` });
      for (const id of ['stopBtn', 'statusKiln', 'statusBadge', 'lidPanel']) await expect.soft(operator.text(id), `${state}: ${id}`).toBeInViewport({ ratio: 1 });
      expect.soft(await page.evaluate(findProblems), state).toEqual([]);
    });
  });
}

for (const colorScheme of ['dark', 'light'] as const) {
  for (const [name, width, height] of [SIZES[0], SIZES[5]]) {
    test(`${scenario('layout', 'Everything can be read and used by everyone')} (${colorScheme}, ${name})`, async ({ operator, sim, browserName }) => {
      test.setTimeout(120000);
      const { page } = operator;
      const folder = `../build/screenshots/${browserName}-${colorScheme}-${name}`;
      mkdirSync(folder, { recursive: true });
      await page.setViewportSize({ width, height });
      await page.emulateMedia({ colorScheme });
      const session = browserName === 'chromium' ? await page.context().newCDPSession(page) : null;
      await visitAll(operator, sim, async state => {
        await page.screenshot({ path: `${folder}/${state}.png` });
        const { violations } = await new AxeBuilder({ page }).analyze();
        const found = violations.map(({ id, nodes }) => `${id}: ${nodes.slice(0, 5).map(node => `${node.target.join(' ')} ${node.any[0]?.message ?? ''}`).join('; ')}`);
        expect.soft(found, state).toEqual([]);
        if (!session || !['running', 'paused', 'fault', 'system'].includes(state)) return;
        for (const type of ['protanopia', 'deuteranopia', 'tritanopia'] as const) {
          await session.send('Emulation.setEmulatedVisionDeficiency', { type });
          await page.screenshot({ path: `${folder}/${state}-${type}.png` });
        }
        await session.send('Emulation.setEmulatedVisionDeficiency', { type: 'none' });
      });
    });
  }
}

test(scenario('layout', 'The charts follow the light or dark setting'), async ({ operator }) => {
  const { page } = operator;
  await page.emulateMedia({ colorScheme: 'dark' });
  await operator.open();
  const chart = page.locator('#chartContainer canvas');
  await expect(chart).toBeVisible();
  /** The lightness of the chart's text, from 0 to 1 */
  const getText = () => chart.evaluate((canvas: HTMLCanvasElement) => {
    const { data } = canvas.getContext('2d')!.getImageData(0, 0, canvas.width, canvas.height);
    let total = 0;
    let count = 0;
    for (let i = 0; i < data.length; i += 4) {
      if (data[i + 3] < 250) continue;
      total += (data[i] + data[i + 1] + data[i + 2]) / 765;
      count++;
    }
    return total / count;
  });
  const dark = await getText();
  await page.emulateMedia({ colorScheme: 'light' });
  await expect.poll(async () => Math.abs(await getText() - dark)).toBeGreaterThan(0.1);
  await expect(page.locator('body')).toHaveCSS('background-color', 'rgb(244, 241, 238)');
});

test(scenario('layout', 'The other pages are under More on a phone'), async ({ operator }) => {
  const { page } = operator;
  await page.emulateMedia({ colorScheme: 'dark' });
  await page.setViewportSize({ width: 390, height: 844 });
  await operator.open();
  const menu = page.locator('.nav');
  await expect(menu.getByRole('link')).toHaveText(['Dashboard', 'Profiles', 'Logs', 'More']);
  await menu.getByRole('link', { name: 'More' }).click();
  await operator.text('view-more').getByRole('link', { name: 'System' }).click();
  await expect(operator.text('view-system')).toBeVisible();
  await expect(menu.getByText('More')).toHaveCSS('color', 'rgb(255, 107, 74)');
  await page.setViewportSize({ width: 1024, height: 768 });
  await expect(menu.getByRole('link')).toHaveText(['Dashboard', 'Profiles', 'Logs', 'Preferences', 'System', 'About']);
});

test(scenario('layout', 'The chart fills a phone held sideways'), async ({ operator }) => {
  await operator.page.setViewportSize({ width: 844, height: 390 });
  await operator.open();
  const card = await operator.page.locator('.chart-card').boundingBox();
  expect(card!.height).toBeGreaterThan(365);
  expect((await operator.text('chartContainer').boundingBox())!.height).toBeGreaterThan(230);
});
