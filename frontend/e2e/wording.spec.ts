import { expect, scenario, test } from './furnace';
import type { Operator } from './furnace';

const NAMES = ['furnace', 'kiln', 'oven'];

/** Everything that could be read, heard, or hovered over, shown or not. The About page names all three */
function readPage(operator: Operator) {
  return operator.page.evaluate(() => {
    const texts = [document.title];
    const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
    while (walker.nextNode()) {
      if (!walker.currentNode.parentElement!.closest('#view-about, script, style, #pref_Equipment_Type')) texts.push(walker.currentNode.nodeValue ?? '');
    }
    document.body.querySelectorAll('*').forEach(el => {
      for (const name of ['title', 'aria-label', 'aria-valuetext', 'placeholder']) if (!el.closest('#view-about')) texts.push(el.getAttribute(name) ?? '');
    });
    return texts.map(text => text.trim()).filter(Boolean);
  });
}

NAMES.forEach((name, type) => {
  test(`${scenario('wording', 'The page uses the name of my equipment')} (${name})`, async ({ operator }) => {
    test.setTimeout(60000);
    const others = new RegExp(NAMES.filter(other => other !== name).join('|'), 'i');
    const check = async (when: string) => {
      const wrong = (await readPage(operator)).filter(text => others.test(text));
      expect(wrong, when).toEqual([]);
    };
    await operator.open();
    await operator.setPreference('Equipment_Type', String(type));
    const capital = name[0].toUpperCase() + name.slice(1);
    await expect(operator.page.locator('.logo')).toHaveText(capital);
    await expect(operator.page).toHaveTitle('20°C OFF');
    await expect(operator.page.locator('#chartLegend')).toContainText(capital);

    await check('off');
    await operator.setMode('profile');
    await operator.load();
    await expect(operator.hint).toContainText(`Press ON at the ${name}`);
    await expect(operator.text('startNote')).toContainText(`press ON at the ${name}`);
    await check('ready, no power');
    await operator.pressOn();
    await operator.start();
    await operator.page.locator('#chartContainer .u-over').hover();
    await expect(operator.text('chartTip')).toBeVisible();
    await check('running');
    for (const view of ['profiles', 'logs', 'preferences', 'system', 'editor']) {
      await operator.go(`#/${view}`);
      await expect(operator.text(`view-${view}`)).toBeVisible();
      await operator.page.waitForTimeout(300);
      await check(view);
    }
    await operator.go('#/');
    await operator.setLid(true);
    await expect(operator.badge).toHaveText('Paused');
    await check('paused');
    await operator.setFault(`${capital} thermocouple failed`, true);
    await operator.expectFault(201);
    await expect(operator.text('errorMessage')).toHaveText(`Error 201: ${capital} thermocouple fault: open circuit`);
    await operator.text('clearFaultBtn').click();
    await expect(operator.commandError).toContainText('Press Clear Fault once');
    await check('fault');
    await operator.disconnect();
    await expect(operator.connectionBanner).toContainText(`connect to the ${name}`);
    await check('disconnected');

    // Known before it connects
    await operator.page.reload();
    await expect(operator.page.locator('.logo')).toHaveText(capital);
  });
});

test(scenario('wording', 'A fault says what is wrong and what to do'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.setFault('Case thermocouple failed', true);
  await operator.expectFault(202);
  await expect(operator.text('errorMessage')).toHaveText('Error 202: Case thermocouple fault: open circuit');
  await expect(operator.faultBanner.locator('li')).toHaveText([
    'Fix the cause.', 'Press Clear Fault.', 'Press ON at the furnace.', 'Choose Manual to hold a temperature, or load a profile.',
  ]);
  await operator.text('clearFaultBtn').click();
  await expect(operator.commandError).toHaveText("Error 202: Case thermocouple fault: open circuit. Press Clear Fault once it's fixed.");
  await operator.setFault('Case thermocouple failed', false);
  await operator.text('clearFaultBtn').click();
  await expect(operator.badge).toHaveText('Off');

  await operator.setFault('SSR stuck on', true);
  await operator.pressOn();
  await operator.setMode('manual');
  await operator.text('tempInput').fill('100');
  await operator.text('tempSetBtn').click();
  await operator.expectFault(301);
  await expect(operator.text('errorMessage')).toHaveText('Error 301: SSR stuck on: current while commanded off. Switch off at the disconnect now.');
});

test(scenario('wording', 'A refused command says what to do instead'), async ({ operator, page }) => {
  await operator.open();
  await operator.run();
  // The page doesn't offer these, but another browser's may be out of date
  const refuse = async (action: string, params: object, reason: string) => {
    await page.evaluate(([a, p]) => { (window as any).sendCommand(a, p); }, [action, params] as const);
    await expect(operator.commandError).toHaveText(reason);
  };
  await refuse('load', { profile: 'test-profile.json' }, 'The furnace is heating. Press Stop first.');
  await refuse('set_temp', { temperature: 100 }, 'Choose Manual first.');
  await operator.text('stopBtn').click();
  await operator.text('sidebarClearBtn').click();
  await refuse('start', {}, 'Load a profile first.');
  await operator.setMode('manual');
  await operator.text('tempSetBtn').click();
  await expect(operator.commandError).toHaveText('Enter a temperature first.');
  await operator.text('tempInput').fill('1500');
  await operator.text('tempSetBtn').click();
  await expect(operator.commandError).toHaveText('Enter a temperature between 20°C and 1200°C.');
});

test(scenario('wording', 'Switch between °C and °F'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load('hardening.json');
  await operator.text('jumpOpenBtn').click();
  await expect(operator.text('startNotes')).toContainText('of the profile left');

  // Where a temperature is on the chart
  const getHeight = () => operator.page.evaluate(() => {
    const canvas = document.querySelector<HTMLCanvasElement>('#chartContainer canvas')!;
    const { data, width, height } = canvas.getContext('2d')!.getImageData(0, 0, canvas.width, canvas.height);
    const rows: number[] = [];
    // The profile's line is the only thing this color
    for (let i = 0; i < width * height; i++) if (data[i * 4] === 11 && data[i * 4 + 1] === 100 && data[i * 4 + 2] === 128) rows.push(Math.floor(i / width));
    return [rows[0], rows[rows.length - 1]];
  });
  const before = await getHeight();
  expect(before[1]).toBeGreaterThan(before[0]);

  await operator.text('jumpTemp').fill('100');
  await operator.text('unitF').click();
  await expect(operator.text('unitF')).toHaveAttribute('aria-pressed', 'true');
  await expect(operator.text('jumpTemp')).toHaveValue('212');
  expect(await getHeight()).toEqual(before);

  await operator.text('jumpOpenBtn').click();
  await operator.start();
  for (const id of ['statusKiln', 'statusTarget', 'dashCase']) await expect(operator.text(id)).toHaveText(/^\d+\.\d°F$/);
  expect(await operator.number('statusKiln')).toBeGreaterThan(60);
  for (const view of ['', 'profiles', 'system']) {
    await operator.go(`#/${view}`);
    await operator.page.waitForTimeout(700);
    const shown = await operator.page.locator('body').innerText();
    expect(shown.replace(/^°C$/gm, ''), view).not.toContain('°C');
    expect(shown).toContain('°F');
  }

  await operator.page.reload();
  await operator.expectLive();
  await expect(operator.text('statusKiln')).toHaveText(/°F$/);
  await operator.text('unitC').click();
  await expect(operator.text('statusKiln')).toHaveText(/°C$/);
  expect(await operator.number('statusKiln')).toBeLessThan(60);
});

test(scenario('wording', 'A temperature typed in °F is never taken as °C'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.text('unitF').click();
  await operator.setMode('manual');
  await operator.text('tempInput').fill('2500');
  await operator.text('tempSetBtn').click();
  await expect(operator.commandError).toHaveText('Enter a temperature between 68°F and 2192°F.');
  await operator.hold(1500);
  await expect(operator.text('statusTarget')).toHaveText('1500.0°F');
  await operator.text('unitC').click();
  await expect(operator.text('statusTarget')).toHaveText('815.6°C');
  await expect(operator.text('tempInput')).toHaveValue('815.6');
});

test(scenario('wording', 'A profile keeps its own unit'), async ({ operator }) => {
  await operator.open('#/profiles');
  await operator.text('unitF').click();
  await operator.button('New Profile').click();
  await expect(operator.text('editorUnitF')).toHaveAttribute('aria-pressed', 'true');
  await expect(operator.text('editorStart')).toHaveValue('68');
  await expect(operator.text('step0_target')).toHaveValue('1000');
  await operator.go('#/profiles');
  await operator.row('profilesTableBody', 'test-profile.json').getByText('Edit').click();
  await expect(operator.text('editorUnitC')).toHaveAttribute('aria-pressed', 'true');
  await expect(operator.text('step0_target')).toHaveValue('100');
  await expect(operator.text('statusKiln')).toHaveText(/°F$/);
});
