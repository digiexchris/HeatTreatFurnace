import type { Page } from '@playwright/test';
import { expect, scenario, test } from './furnace';
import type { Simulator } from './furnace';

const SLOWLY = 90; // Milliseconds. Clicks closer together than 60 count as turning quickly

class Panel {
  constructor(readonly page: Page) {}

  static async open(page: Page, sim: Simulator) {
    const panel = new Panel(await page.context().newPage());
    await panel.page.goto(`${sim.url}/panel`);
    await panel.expect(/MENU/);
    return panel;
  }

  expect(text: string | RegExp, timeout = 5000) {
    return expect(this.page.locator('#text')).toContainText(text, { timeout });
  }

  press() { return this.use('Press the knob'); }
  start() { return this.use('START'); }
  stop() { return this.use('STOP'); }

  async turn(clicks = 1) {
    for (let i = 0; i < clicks; i++) await this.use('Turn the knob right');
  }

  async lineWith(text: RegExp) {
    const lines = ((await this.page.locator('#text').textContent()) ?? '').split('\n');
    return lines.find(line => text.test(line)) ?? '';
  }

  private async use(name: string) {
    await this.page.getByRole('button', { name, exact: true }).click();
    await this.page.waitForTimeout(SLOWLY);
  }
}

/** START has to be pressed twice, not double-pressed */
async function confirm(panel: Panel) {
  await panel.expect('START: yes');
  await panel.page.waitForTimeout(600);
  await panel.start();
}

test(scenario('panel', 'Open the front panel from the simulator controls'), async ({ operator, page }) => {
  await operator.open();
  const opening = page.context().waitForEvent('page');
  await page.getByRole('link', { name: 'Front Panel' }).click();
  const panel = new Panel(await opening);
  await panel.expect('OFF');
  await panel.expect('MENU');
  await expect(panel.page.locator('#lost')).toBeHidden();
  const lit = await panel.page.locator('canvas').evaluate((canvas: HTMLCanvasElement) =>
    canvas.getContext('2d')!.getImageData(0, 0, 128, 64).data.filter((value, i) => i % 4 === 0 && value > 200).length);
  expect(lit).toBeGreaterThan(500);
});

test(scenario('panel', 'Load a profile and run it from the front panel'), async ({ operator, page, sim }) => {
  await operator.open();
  await operator.pressOn();
  const panel = await Panel.open(page, sim);
  await panel.press();
  await panel.expect('Load a profile');
  await panel.press();
  await panel.expect('LOAD A PROFILE');
  await panel.press();
  await panel.expect('READY');
  await expect(operator.badge).toHaveText('Ready');
  await panel.start();
  await panel.expect('START PROFILE?');
  await expect(operator.badge).toHaveText('Ready');
  await confirm(panel);
  await expect(operator.badge).toHaveText('Running');
  await panel.stop();
  await expect(operator.badge).toHaveText('Stopped');
  await panel.expect('STOPPED');
});

test(scenario('panel', 'Jump to another point from the front panel'), async ({ operator, page, sim }) => {
  await operator.open();
  await operator.run();
  const panel = await Panel.open(page, sim);
  await panel.press();
  await panel.expect('Jump to a point');
  await panel.press();
  await panel.expect('Jump to');
  await panel.turn(3);
  const chosen = await panel.lineWith(/^Jump to/);
  await panel.press();
  await panel.expect('JUMP TO HERE?');
  await expect(operator.badge).toHaveText('Running');
  await panel.press();
  await panel.press();
  await panel.press();
  await panel.expect('Jump to');
  expect(await panel.lineWith(/^Jump to/)).not.toBe(chosen);
  await panel.turn(3);
  expect(await panel.lineWith(/^Jump to/)).toBe(chosen);
  await panel.start();
  await confirm(panel);
  await expect(operator.badge).toHaveText('Running');
  await panel.press();
  await panel.press();
  await panel.expect(chosen);
});

test(scenario('panel', 'The front panel goes back to its main screen by itself'), async ({ operator, page, sim }) => {
  await operator.open();
  await operator.setPreference('Panel_Timeout', '5');
  const panel = await Panel.open(page, sim);
  await panel.press();
  await panel.expect('Load a profile');
  await panel.page.waitForTimeout(3000);
  await panel.expect('Load a profile');
  await expect(panel.page.locator('#text')).not.toContainText('Load a profile', { timeout: 4000 });
  await panel.expect('OFF');
});

test(scenario('panel', "The front panel says why it can't start"), async ({ operator, page, sim }) => {
  await operator.open();
  await operator.load();
  const panel = await Panel.open(page, sim);
  await panel.expect('MAIN POWER');
  await panel.start();
  await panel.expect('Press ON');
  await expect(operator.badge).toHaveText('Ready');
});
