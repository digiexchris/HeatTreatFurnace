// The charts' colours, from the page's styles, which follow the device's light or dark setting

const NAMES = {
  furnace: '--heat', catchingUp: '--wait', plan: '--plan', case: '--case', now: '--now', text: '--text-soft', grid: '--primary',
  label: '--text', onLabel: '--bg', power: '--heat-fill', waiting: '--wait-fill',
};

export const COLORS = { ...NAMES };

function readColors() {
  const styles = window.getComputedStyle(document.documentElement);
  for (const [key, name] of Object.entries(NAMES)) COLORS[key as keyof typeof NAMES] = styles.getPropertyValue(name).trim();
}

const listeners: (() => void)[] = [];

export function onColorChange(listener: () => void) {
  listeners.push(listener);
}

export function initColors() {
  readColors();
  window.matchMedia('(prefers-color-scheme: light)').addEventListener('change', () => {
    readColors();
    listeners.forEach(listener => listener());
  });
}
