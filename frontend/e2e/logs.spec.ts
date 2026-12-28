import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { expect, scenario, test } from './furnace';
import type { Operator, Simulator } from './furnace';

const HEADER = 'time,clock_s,event,segment,target_c,kiln_c,case_c,power_pct,average_a,kwh,place_s,waiting,firmware';

/** One row a minute, from noon in UTC, before the furnace's first startup, which is at 600 */
function writeLog(sim: Simulator, name: string, rows: [event: string, segment: number, target: number, temp: number, waiting: number][]) {
  const lines = rows.map(([event, segment, target, temp, waiting], i) =>
    `2026-06-01T12:${String(i).padStart(2, '0')}:00Z,${Math.min(i * 60, 599)},${event},${segment},${target},${temp},25.0,50,15.0,${(i * 0.06).toFixed(3)},${i * 60},${waiting},`);
  writeFileSync(join(sim.dir, 'data/logs', name), `${[HEADER, ...lines].join('\n')}\n`);
}

const card = (operator: Operator, title: string) => operator.page.locator('#logCards > div', { has: operator.page.getByText(title, { exact: true }) }).locator('dd').first();

async function view(operator: Operator, name: string) {
  await operator.go('#/logs');
  await operator.page.locator('#logsTableBody tr', { hasText: name }).getByRole('button', { name: 'View Chart' }).click();
  await expect(operator.text('view-log')).toBeVisible();
}

test(scenario('logs', 'View a run as a chart'), async ({ operator, sim }) => {
  await operator.open();
  writeLog(sim, '00001_hardening.csv', [
    ['start', 1, 20, 20, 0], ['', 1, 60, 50, 0], ['', 1, 100, 60, 0], ['', 1, 100, 70, 1], ['', 1, 100, 80, 1], ['', 1, 100, 98, 0],
    ['segment', 2, 100, 100, 0], ['', 2, 150, 140, 0], ['', 2, 200, 195, 0], ['', 2, 200, 212.4, 0], ['completed', 2, 200, 201, 0],
  ]);
  await view(operator, 'hardening');
  await expect(operator.text('logTitle')).toHaveText('hardening');
  await expect(operator.text('logWhen')).toContainText('June 1');
  await expect(card(operator, 'Result')).toHaveText('Completed');
  await expect(card(operator, 'Run Time')).toHaveText('10 min');
  await expect(card(operator, 'Highest')).toHaveText('212.4°C');
  await expect(card(operator, 'Energy')).toHaveText('0.60 kWh');
  await expect(operator.page.locator('#logChart canvas')).toBeVisible();
  await expect(operator.page.locator('#logEvents li span:last-child')).toHaveText([
    'Started at step 1', 'Holding 100.0°C', 'Catching up to the profile. Added 2 min', 'Step 2', 'Holding 200.0°C', 'Completed',
  ]);
  await expect(operator.text('logWaitKey')).toBeVisible();
  await expect(operator.page.locator('.nav-item.active')).toHaveText('Logs');

  await operator.text('unitF').click();
  await expect(card(operator, 'Highest')).toHaveText('414.3°F');
  await expect(operator.text('logEvents')).toContainText('Holding 392.0°F');

  // A link straight to it works too
  await operator.page.reload();
  await expect(card(operator, 'Result')).toHaveText('Completed');
  const [download] = await Promise.all([operator.page.waitForEvent('download'), operator.text('logDownload').click()]);
  expect(download.suggestedFilename()).toBe('00001_2026-06-01_hardening.csv');
  await operator.page.getByRole('link', { name: 'Back to Logs' }).click();
  await expect(operator.text('view-logs')).toBeVisible();
});

test(scenario('logs', 'Every way that a run can end'), async ({ operator, sim }) => {
  await operator.open();
  for (const [event, result] of [['completed', 'Completed'], ['stop', 'Stopped'], ['fault 301', 'Fault 301'], ['lid open', 'Paused'], ['', 'Cut off']]) {
    const name = `00001_${result.toLowerCase().replace(/ /g, '-')}.csv`;
    writeLog(sim, name, [['start', 1, 20, 20, 0], [event, 1, 30, 30, 0]]);
    await view(operator, name);
    await expect(card(operator, 'Result')).toHaveText(result);
  }
  await operator.go('#/');
  await operator.run();
  // Rows are written every 5 minutes
  await operator.setSpeed(100);
  await expect(operator.text('dashRunTime')).toHaveText(/^([6-9]|1\d) min$/, { timeout: 20000 });
  await operator.setSpeed(1);
  await view(operator, 'test-profile');
  await expect(card(operator, 'Result')).toHaveText('Running');
  await expect(operator.text('logWhen')).toHaveText(/^Today, .* to now$/);
});

test(scenario('logs', "A log that can't be shown"), async ({ operator, sim }) => {
  await operator.open();
  writeFileSync(join(sim.dir, 'data/logs/00001_damaged.csv'), 'nothing useful\n');
  await view(operator, 'damaged');
  await expect(operator.text('logError')).toContainText("damaged can't be shown");
  await expect(operator.text('logError')).toContainText('Download it to see what it holds');
  await expect(operator.text('logDetails')).toBeHidden();
  await expect(operator.text('logDownload')).toBeVisible();
});
