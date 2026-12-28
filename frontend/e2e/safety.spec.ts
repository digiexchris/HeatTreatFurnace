import { expect, scenario, test } from './furnace';

test(scenario('safety', 'The power self-test finds a failed part before heating'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.load();
  for (const [fault, code] of [['SSR stuck on', 301], ['Element failed', 302]] as const) {
    await operator.setFault(fault, true);
    await operator.text('startBtn').click();
    await operator.expectFault(code);
    await expect(operator.text('dashRunTime')).toHaveText('--');
    await operator.setFault(fault, false);
    await operator.text('clearFaultBtn').click();
    await expect(operator.badge).toHaveText('Off');
    await operator.pressOn();
    await operator.setMode('profile');
    await expect(operator.badge).toHaveText('Ready');
  }
});

test(scenario('safety', 'K1 is stuck closed'), async ({ operator }) => {
  await operator.open();
  await operator.setFault('Heater contactor (K1) stuck closed', true);
  await operator.expectFault(402);
});

test(scenario('safety', 'A front panel button is stuck when the furnace starts up'), async ({ operator }) => {
  await operator.open();
  await operator.setFault('START button stuck since startup', true);
  await operator.expectFault(601);
  await operator.text('clearFaultBtn').click();
  await expect(operator.commandError).toHaveText("Error 601: START button stuck on the front panel. Press Clear Fault once it's fixed.");
  await operator.setFault('START button stuck since startup', false);
  await operator.text('clearFaultBtn').click();
  await expect(operator.badge).toHaveText('Off');
});

test(scenario('safety', 'The SSR sticks on while heating'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(500);
  await operator.setFault('SSR stuck on', true);
  await operator.page.waitForTimeout(2000);
  await expect(operator.badge).toHaveText('Holding');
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
  await expect(operator.badge).toHaveText('Off');
  await operator.setMode('profile');
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.hint).toContainText('Press ON at the furnace');
  await operator.pressOn();
  await operator.page.waitForTimeout(1000);
  await expect(operator.badge).toHaveText('Stopped');
  await operator.start();
});

test(scenario('safety', 'K2 stays closed when a fault trips it'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setFault('Main contactor (K2) stuck closed', true);
  await operator.setFault('Case overheated', true);
  await operator.expectFault(103);
  await expect(operator.text('errorMessage')).toContainText('403');
});

test(scenario('safety', 'The furnace thermocouple falls out of place'), async ({ operator }) => {
  await operator.open();
  await operator.pressOn();
  await operator.hold(500);
  await operator.setFault('Furnace thermocouple out of place', true);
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
  await expect(operator.badge).toHaveText('Off');
});

test(scenario('safety', 'Opening the lid pauses a run, and closing it carries on'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setLid(true);
  await expect(operator.badge).toHaveText('Paused');
  await expect(operator.hint).toContainText('Paused because the lid is open. Heating starts again by itself when the lid closes. If it stays open, the run stops in 15 min.');
  await expect(operator.text('dashHeat')).toHaveText('0%');
  await expect(operator.text('stopBtn')).toBeEnabled();
  await operator.setLid(false);
  await expect(operator.badge).toHaveText('Running', { timeout: 10000 });

  await operator.setLid(true);
  await expect(operator.badge).toHaveText('Paused');
  await operator.text('stopBtn').click();
  await expect(operator.badge).toHaveText('Stopped');
  await expect(operator.text('startBtn')).toBeDisabled();
  await expect(operator.hint).toContainText('Close the lid, then press Start to resume.');
});

test(scenario('safety', 'A lid left open too long ends the run'), async ({ operator }) => {
  await operator.open();
  await operator.run();
  await operator.setLid(true);
  await operator.setSpeed(100);
  await expect(operator.badge).toHaveText('Stopped', { timeout: 20000 });
  await expect(operator.hint).toContainText('Stopped because the lid was open for too long. Close the lid, then press Start to resume.');
  await operator.setLid(false);
  await expect(operator.text('startBtn')).toBeEnabled();
  await expect(operator.badge).toHaveText('Stopped');
});
