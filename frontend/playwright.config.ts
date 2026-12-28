import { defineConfig } from '@playwright/test';

// Each test starts its own simulator. Build it first with: cmake --build --preset simulator
export default defineConfig({
  testDir: 'e2e',
  outputDir: '../build/e2e',
  fullyParallel: true,
  workers: 4,
  forbidOnly: Boolean(process.env.CI),
  reporter: process.env.CI ? [['list'], ['github']] : 'list',
  use: { viewport: { width: 1300, height: 950 }, trace: 'retain-on-failure', actionTimeout: 5000 },
  expect: { timeout: 8000 },
  projects: [
    { name: 'chromium' },
    // The engine behind every browser on iPhones and iPads
    { name: 'webkit', use: { browserName: 'webkit' }, testMatch: 'layout.spec.ts', grep: /\((phone|small phone|tablet)|light, phone|sideways|under More/ },
  ],
});
