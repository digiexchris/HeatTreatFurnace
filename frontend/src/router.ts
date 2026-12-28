// Hash-based router

import { chart } from './state.js';
import { initChart } from './chart/dashboard.js';
import { loadProfileList } from './views/profiles.js';
import { openEditor } from './views/editor.js';
import { loadLog, loadLogsList } from './views/logs.js';
import { arePreferencesChanged, loadPreferences } from './views/preferences.js';
import { loadSystem } from './views/system.js';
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
  document.querySelector('.content')?.scrollTo(0, 0);

  // Update nav (don't highlight for editor)
  document.querySelectorAll<HTMLElement>('.nav-item').forEach(n => {
    const href = n.getAttribute('href');
    n.classList.toggle('active',
      href === `#/${hash}` ||
      (hash === '' && href === '#/') ||
      (viewId === 'editor' && href === '#/profiles') ||
      (viewId === 'log' && href === '#/logs'),
    );
    n.toggleAttribute('aria-current', false);
    if (n.classList.contains('active')) n.setAttribute('aria-current', 'page');
    // On a phone, these pages are found under More
    n.classList.toggle('within', n.dataset.view === 'more' && ['more', 'preferences', 'system', 'about'].includes(viewId));
  });

  loadView(viewId);
}

// After connecting
export function reloadView() {
  const viewId = window.location.hash.slice(2).split('/')[0] || 'dashboard';
  loadView(viewId);
}

function loadView(viewId: string) {
  if (viewId === 'profiles') loadProfileList();
  if (viewId === 'editor') openEditor();
  if (viewId === 'logs') loadLogsList();
  if (viewId === 'log') void loadLog();
  // What was typed is still there when coming back to the page
  if (viewId === 'preferences' && !arePreferencesChanged()) loadPreferences();
  if (viewId === 'system') loadSystem();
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

