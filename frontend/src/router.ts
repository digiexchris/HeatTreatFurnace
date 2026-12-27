// Hash-based router

import { chart } from './state.js';
import { initChart } from './chart/dashboard.js';
import { loadProfileList } from './views/profiles.js';
import { openEditor } from './views/editor.js';
import { loadLogsList } from './views/logs.js';
import { arePreferencesChanged, loadPreferences } from './views/preferences.js';
import { loadDebugInfo } from './views/debug.js';
import { loadAboutInfo } from './views/about.js';

export function navigate() {
  const requested = window.location.hash.slice(2).split('/')[0] || 'dashboard';
  const isKnown = document.getElementById(`view-${requested}`) !== null;
  if (!isKnown || !window.location.hash) window.history.replaceState(null, '', '#/');
  const hash = window.location.hash.slice(2);
  const viewId = isKnown ? requested : 'dashboard';

  // Update views
  document.querySelectorAll<HTMLElement>('.view').forEach(v => v.classList.remove('active'));
  const view = document.getElementById(`view-${viewId}`);
  if (view) view.classList.add('active');

  // Update nav (don't highlight for editor)
  document.querySelectorAll<HTMLElement>('.nav-item').forEach(n => {
    const href = n.getAttribute('href');
    n.classList.toggle('active',
      href === `#/${hash}` ||
      (hash === '' && href === '#/') ||
      (viewId === 'editor' && href === '#/profiles'),
    );
  });

  loadView(viewId);
}

// After connecting. Leaves the editor and changed preferences alone
export function reloadView() {
  const viewId = window.location.hash.slice(2).split('/')[0] || 'dashboard';
  if (viewId === 'preferences' && arePreferencesChanged()) return;
  loadView(viewId);
}

function loadView(viewId: string) {
  if (viewId === 'profiles') loadProfileList();
  if (viewId === 'editor') openEditor();
  if (viewId === 'logs') loadLogsList();
  if (viewId === 'preferences') loadPreferences();
  if (viewId === 'debug') loadDebugInfo();
  if (viewId === 'about') loadAboutInfo();
  if (viewId === 'dashboard' || viewId === '') {
    if (!chart) {
      window.setTimeout(initChart, 100);
    }
  }
}

export function initRouter() {
  window.addEventListener('hashchange', navigate);
}

