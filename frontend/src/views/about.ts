// About view

import { fetchDetails } from './system.js';

export async function loadAboutInfo() {
  const version = document.getElementById('aboutVersion');
  if (!version) return;
  version.textContent = await fetchDetails().then(details => String(details.VERSION ?? 'Unknown'), () => 'Unknown until connected');
}
