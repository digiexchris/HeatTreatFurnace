import { test as base, expect } from '@playwright/test';
import type { Locator, Page } from '@playwright/test';
import { spawn } from 'node:child_process';
import type { ChildProcess } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, openSync, readFileSync, readdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '../..');
const BINARY = process.env.SIMULATOR ?? join(ROOT, 'build/simulator/firmware/simulator/furnace_simulator');

/** The simulator, with its own copies of the profiles and saved data */
export class Simulator {
  readonly url: string;
  readonly profilesDir: string;
  private process: ChildProcess | null = null;

  constructor(readonly dir: string, private readonly port: number) {
    this.url = `http://localhost:${port}`;
    this.profilesDir = join(dir, 'profiles');
    mkdirSync(dir, { recursive: true });
    cpSync(join(ROOT, 'firmware/simulator/profiles'), this.profilesDir, { recursive: true });
  }

  async start() {
    if (!existsSync(BINARY)) throw new Error(`Build the simulator first: ${BINARY} is missing`);
    const log = openSync(join(this.dir, 'simulator.log'), 'a');
    this.process = spawn(BINARY, [
      '-p', String(this.port), '-d', this.profilesDir, '-w', join(ROOT, 'frontend/dist'), '-s', join(this.dir, 'data'),
    ], { stdio: ['ignore', log, log] });
    await expect.poll(() => fetch(this.url).then(r => r.status, () => 0), { intervals: [50] }).toBe(200);
    if (this.process.exitCode !== null) throw new Error(`Port ${this.port} is in use`);
  }

  /** Without warning, as in a power cut */
  async kill() {
    const child = this.process;
    this.process = null;
    if (!child || child.exitCode !== null) return;
    const exit = new Promise(resolve => child.once('exit', resolve));
    child.kill('SIGKILL');
    await exit;
  }

  post(path: string, init: RequestInit = {}) {
    return fetch(this.url + path, { method: 'POST', ...init });
  }

  profile(name: string) {
    return readFileSync(join(this.profilesDir, name), 'utf8');
  }

  hasProfile(name: string) {
    return readdirSync(this.profilesDir).includes(name);
  }
}

/** The web page, in the operator's terms */
export class Operator {
  /** The browser's own pop-ups. The page should never open one */
  readonly dialogs: string[] = [];
  readonly errors: string[] = [];

  constructor(readonly page: Page, private readonly sim: Simulator) {
    page.on('pageerror', error => this.errors.push(String(error)));
    page.on('dialog', dialog => {
      this.dialogs.push(dialog.message());
      void dialog.dismiss();
    });
  }

  get badge() { return this.page.locator('#statusBadge'); }
  get connection() { return this.page.locator('#connection span'); }
  get hint() { return this.page.locator('#controlHint'); }
  get commandError() { return this.page.locator('#commandError'); }
  get faultBanner() { return this.page.locator('#faultBanner'); }
  get connectionBanner() { return this.page.locator('#connectionBanner'); }
  text(id: string) { return this.page.locator(`#${id}`); }

  async open(hash = '#/') {
    await this.page.goto(`${this.sim.url}/${hash}`);
    await this.expectLive();
  }

  async expectLive() {
    await expect(this.connection).toHaveText('Connected');
    await expect(this.badge).not.toHaveText(/reading|Connecting/);
    await expect(this.text('statusKiln')).toHaveText(/^-?\d+\.\d°[CF]$/);
  }

  go(hash: string) {
    return this.page.evaluate(h => { window.location.hash = h; }, hash);
  }

  /** Answer the question that the page is asking */
  async answer(question: string, answer: string) {
    const dialog = this.page.getByRole('dialog', { name: question });
    await dialog.getByRole('button', { name: answer, exact: true }).click();
    await expect(dialog).toBeHidden();
  }

  button(name: string) {
    return this.page.locator('button:visible', { hasText: name });
  }

  async openConnectionMenu() {
    if (await this.text('connectionMenu').getAttribute('open') !== null) return;
    await this.text('connection').click();
    // Filled in as it opens, which would overwrite anything typed sooner
    await expect(this.text('furnaceAddress')).not.toHaveValue('');
  }

  async connect() {
    await this.openConnectionMenu();
    await this.text('connectBtn').click();
  }

  async disconnect() {
    await this.openConnectionMenu();
    await this.text('disconnectBtn').click();
  }

  async setAddress(address: string) {
    await this.openConnectionMenu();
    await this.text('furnaceAddress').fill(address);
    await this.text('addressSaveBtn').click();
  }

  /** Each reading from the furnace sets the box too, so one just after the click can briefly undo it */
  private async check(box: Locator, isChecked: boolean) {
    if (await box.isChecked() !== isChecked) await box.click();
    await expect(box).toBeChecked({ checked: isChecked });
  }

  async setLid(isOpen: boolean) {
    await this.check(this.text('simulatedLid'), isOpen);
  }

  async setInternet(isConnected: boolean) {
    await this.check(this.text('simulatedInternet'), isConnected);
  }

  async pressOn() {
    await this.page.getByTitle(/^Press ON at the /).click();
    await expect(this.text('mainPowerOff')).toBeHidden();
    await expect(this.hint).not.toContainText('Press ON');
  }

  async pressOff() {
    await this.page.getByTitle(/^Press OFF at the /).click();
  }

  async load(name = 'test-profile.json') {
    await this.page.selectOption('#profileSelect', name);
    await this.page.click('#sidebarLoadBtn');
    await expect(this.badge).toHaveText('Ready');
    await expect(this.modeButton('profile')).toHaveAttribute('aria-pressed', 'true');
  }

  async start() {
    await this.page.click('#startBtn');
    await expect(this.badge).toHaveText('Running');
  }

  async run() {
    await this.pressOn();
    await this.load();
    await this.start();
  }

  modeButton(mode: 'off' | 'profile' | 'manual') {
    return this.text(`mode${mode[0].toUpperCase()}${mode.slice(1)}`);
  }

  async setMode(mode: 'off' | 'profile' | 'manual') {
    const button = this.modeButton(mode);
    await button.click();
    await expect(button).toHaveAttribute('aria-pressed', 'true');
  }

  async hold(target: number) {
    await this.setMode('manual');
    await this.text('tempInput').fill(String(target));
    await this.text('tempSetBtn').click();
    await expect(this.badge).toHaveText('Holding');
  }

  async expectFault(code: number, timeout = 8000) {
    await expect(this.badge).toHaveText(/^Fault \d{3}$/, { timeout });
    await expect(this.text('errorMessage')).toContainText(String(code));
    await expect(this.text('dashHeat')).toHaveText('0%');
  }

  async number(id: string) {
    return parseFloat(await this.text(id).innerText());
  }

  async setSpeed(scale: number) {
    await this.page.locator('#timeScaleSlider').fill(String(scale));
    await expect(this.text('timeScaleLabel')).toHaveText(`${scale}.0x`);
  }

  async setFault(name: string, isActive: boolean) {
    const menu = this.page.locator('details', { hasText: 'Faults' });
    if (await menu.getAttribute('open') === null) await menu.locator('summary').click();
    await this.check(this.page.getByLabel(name), isActive);
    await menu.locator('summary').click();
  }

  async setCondition(name: string, value: number) {
    const menu = this.page.locator('details', { hasText: 'Conditions' });
    if (await menu.getAttribute('open') === null) await menu.locator('summary').click();
    const input = this.page.getByLabel(name);
    await input.fill(String(value));
    await input.press('Enter');
    await input.blur();
    // Long enough for the furnace to send back what it uses
    await this.page.waitForTimeout(600);
    await expect(input).toHaveValue(String(value));
    await menu.locator('summary').click();
  }

  async setPreference(name: string, value: string) {
    await this.go('#/preferences');
    const input = this.text(`pref_${name}`);
    await input.waitFor();
    if (await input.evaluate(el => el.tagName) === 'SELECT') await input.selectOption(value);
    else if (await input.getAttribute('type') === 'checkbox') await input.setChecked(value === '1');
    else await input.fill(value);
    await this.button('Save Preferences').click();
    await expect(this.text('prefsStatus')).toHaveText(/^(Preferences saved|Nothing has changed)\.$/);
    await this.go('#/');
  }

  row(table: string, name: string) {
    name = name.replace(/\.json$/, '');
    return this.page.locator(`#${table} tr`, { has: this.page.getByRole('cell', { name, exact: true }) });
  }
}

export const test = base.extend<{ sim: Simulator; operator: Operator }>({
  sim: async ({}, use, info) => {
    const sim = new Simulator(info.outputPath('simulator'), 5300 + info.parallelIndex);
    await sim.start();
    await use(sim);
    await sim.kill();
  },
  operator: async ({ page, sim }, use) => {
    const operator = new Operator(page, sim);
    await use(operator);
    expect(operator.errors).toEqual([]);
    expect(operator.dialogs).toEqual([]);
  },
});

const scenarios = new Set(readdirSync(join(ROOT, 'bdd')).filter(name => name.endsWith('.feature'))
  .flatMap(name => [...readFileSync(join(ROOT, 'bdd', name), 'utf8').matchAll(/^\s*Scenario(?: Outline)?: (.+)$/gm)]
    .map(match => `${name.replace('.feature', '')}: ${match[1].trim()}`)));

/** The title of a scenario in bdd/. Fails if there's no such scenario, so the two can't drift apart */
export function scenario(feature: string, name: string): string {
  const title = `${feature}: ${name}`;
  if (!scenarios.has(title)) throw new Error(`No scenario "${name}" in bdd/${feature}.feature`);
  return title;
}

export { expect };
