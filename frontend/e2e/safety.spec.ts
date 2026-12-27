import { expect, scenario, test } from './furnace';

test(scenario('safety', 'The power self-test finds a failed part before heating'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load();
  for (const [fault, code] of [['SSR stuck on', 301], ['Element failed', 302]] as const) {
    await operator.setFault(fault, true);
    await operator.text('startBtn').click();
    await operator.expectFault(code);
    expect(await operator.number('dashEnergy')).toBe(0);
    await operator.setFault(fault, false);
    await operator.text('clearFaultBtn').click();
    await expect(operator.badge).toHaveText('OFF');
    await operator.pressOn();
    await operator.setMode('profile');
    await expect(operator.badge).toHaveText('PROFILE: LOADED');
  }
});

test(scenario('safety', 'K1 is stuck closed'), async ({ operator }) => {
  await operator.open();
  await operator.setFault('K1 stuck closed', true);
  await operator.expectFault(402);
});

test(scenario('safety', 'The SSR sticks on while heating'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(500);
  await operator.setFault('SSR stuck on', true);
  await operator.page.waitForTimeout(2000);
  await expect(operator.badge).toHaveText('MANUAL: ON');
  await operator.setSpeed(5);
  await operator.expectFault(301);
});

test(scenario('safety', 'A fault opens both contactors'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setFault('Case overheated', true);
  await operator.expectFault(103);
  await expect(operator.text('dashCurrent')).toHaveText('0.0 A');
  await operator.setFault('Case overheated', false);
  await operator.text('clearFaultBtn').click();
  await expect(operator.badge).toHaveText('OFF');
  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await expect(operator.hint).toContainText('Press ON at the furnace');
  await operator.pressOn();
  await operator.page.waitForTimeout(1000);
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await operator.start();
});

test(scenario('safety', 'K2 stays closed when a fault trips it'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setFault('K2 stuck closed', true);
  await operator.setFault('Case overheated', true);
  await operator.expectFault(103);
  await expect(operator.text('errorMessage')).toContainText('403');
});

test(scenario('safety', 'The kiln thermocouple falls out of place'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(500);
  await operator.setFault('Kiln thermocouple out of place', true);
  await operator.setSpeed(100);
  await operator.expectFault(104, 25000);
});

test(scenario('safety', 'A fault survives a restart'), async ({ operator, sim }) => {
  await operator.open();
  await operator.setFault('Case overheated', true);
  await operator.expectFault(103);
  await sim.kill();
  await sim.start();
  await operator.expectLive();
  await operator.expectFault(103);
  await operator.text('clearFaultBtn').click();
  await expect(operator.badge).toHaveText('OFF');
});

test(scenario('safety', 'Opening the lid pauses a run, and closing it carries on'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setLid(true);
  await expect(operator.badge).toHaveText('PROFILE: PAUSED');
  await expect(operator.hint).toContainText('Paused because the lid is open. Heating starts again by itself when the lid closes. If it stays open, the run stops in 15 min.');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('stopBtn')).toBeEnabled();
  await operator.setLid(false);
  await expect(operator.badge).toHaveText('PROFILE: RUNNING', { timeout: 10000 });

  await operator.setLid(true);
  await expect(operator.badge).toHaveText('PROFILE: PAUSED');
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
  await expect(operator.text('startBtn')).toBeDisabled();
  await expect(operator.hint).toContainText('Close the lid, then press Start to resume.');
});

test(scenario('safety', 'A lid left open too long ends the run'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setLid(true);
  await operator.setSpeed(100);
  await expect(operator.badge).toHaveText('PROFILE: STOPPED', { timeout: 20000 });
  await expect(operator.hint).toContainText('Stopped because the lid was open for too long. Close the lid, then press Start to resume.');
  await operator.setLid(false);
  await expect(operator.text('startBtn')).toBeEnabled();
  await expect(operator.badge).toHaveText('PROFILE: STOPPED');
});
