// Small graphs of the recent past, for the System page

const LEFT = 44;
const RIGHT = 10;
const TOP = 10;
const BOTTOM = 24;

export interface Plot {
  span: number; // How far back it goes, in seconds
  top: number; // Of the scale. It starts at 0, or bottom
  bottom?: number;
  step: number; // Between labels
  ticks?: number[]; // Where to put them instead
  format?: (value: number) => string;
  bars?: [number, number, number][]; // From and to, in seconds ago, and the value
  faintBars?: [number, number, number][]; // Behind them
  line?: [number, number][]; // Seconds ago, and the value
  isQuiet?: boolean;
}

/** A round step that gives the scale at most 5 labels */
export function findStep(range: number): number {
  const scale = 10 ** Math.floor(Math.log10(Math.max(range, 1) / 4));
  return [1, 2, 2.5, 5, 10].map(n => n * scale).find(step => range / step <= 4) ?? 10 * scale;
}

export function drawPlot(id: string, plot: Plot) {
  const svg = document.getElementById(id);
  const width = svg?.clientWidth ?? 0;
  const height = svg?.clientHeight ?? 0;
  if (!svg || !width) return;
  const bottom = plot.bottom ?? 0;
  const x = (ago: number) => LEFT + (width - LEFT - RIGHT) * (1 - Math.min(Math.max(ago / plot.span, 0), 1));
  const y = (value: number) => TOP + (height - TOP - BOTTOM) * (1 - (Math.min(Math.max(value, bottom), plot.top) - bottom) / (plot.top - bottom));
  let html = '';
  const ticks = plot.ticks ?? Array.from({ length: Math.floor((plot.top - bottom) / plot.step + 1.001) }, (_, i) => bottom + i * plot.step);
  const format = plot.format ?? ((value: number) => String(+value.toFixed(2)));
  for (const value of ticks) {
    html += `<path class="grid" d="M${LEFT} ${y(value)}H${width - RIGHT}"/><text x="${LEFT - 6}" y="${y(value) + 4}" text-anchor="end">${format(value)}</text>`;
  }
  const isShort = plot.span <= 60;
  for (const part of [3, 2, 1, 0]) {
    const ago = plot.span * part / 3;
    const text = part === 0 ? 'now' : isShort ? `${ago} s ago` : `${ago / 60} min ago`;
    html += `<text x="${x(ago)}" y="${height - 6}" text-anchor="${part === 3 ? 'start' : part === 0 ? 'end' : 'middle'}">${text}</text>`;
  }
  const bars = [...(plot.faintBars ?? []).map(bar => [...bar, 'bars faint'] as const), ...(plot.bars ?? []).map(bar => [...bar, 'bars'] as const)];
  for (const [from, to, value, name] of bars) {
    if (to >= plot.span || value <= bottom) continue;
    html += `<rect class="${name}" x="${x(from)}" y="${y(value)}" width="${Math.max(1, x(to) - x(from))}" height="${y(bottom) - y(value)}"/>`;
  }
  const points = (plot.line ?? []).filter(([ago]) => ago <= plot.span);
  if (points.length) html += `<path class="line${plot.isQuiet ? ' quiet' : ''}" d="M${points.map(([ago, v]) => `${x(ago).toFixed(1)} ${y(v).toFixed(1)}`).join('L')}"/>`;
  svg.innerHTML = html;
}
