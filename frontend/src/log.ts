// Reads run logs: the CSV files that the furnace writes for each run and manual hold

import { formatDuration } from './utils.js';

export interface LogRow {
  /** In seconds since 1970 */
  time: number;
  event: string;
  segment: number;
  target: number;
  temp: number;
  /** Average since the row before, in % */
  power: number;
  energyKwh: number | null;
  isWaiting: boolean;
}

export interface LogEvent {
  time: number;
  /** Null for the moments that aren't about one temperature. In °C */
  temp: number | null;
  /** With {temp} where the temperature goes */
  text: string;
}

export interface LogSummary {
  isManual: boolean;
  /** The event that ended it, or empty if it has no end */
  end: string;
  highest: number;
  energyKwh: number | null;
  /** Start to end, including any stops, in seconds */
  duration: number;
  events: LogEvent[];
}

const DAMAGED = 'The log is empty or damaged. Download it to see what it holds.';

export function parseLog(text: string): LogRow[] {
  const [header, ...lines] = text.trim().split('\n');
  const columns = header.split(',');
  const index = (name: string) => {
    const i = columns.indexOf(name);
    if (i < 0) throw new Error(DAMAGED);
    return i;
  };
  const [time, event, segment, target, temp, power, energy, waiting] =
    ['time', 'event', 'segment', 'target_c', 'kiln_c', 'power_pct', 'kwh', 'waiting'].map(index);

  // A power cut can leave half a line at the end
  const rows = lines.map(line => line.split(',')).filter(cells => cells.length === columns.length).map(cells => ({
    time: Date.parse(cells[time]) / 1000,
    event: cells[event],
    segment: Number(cells[segment]),
    target: parseFloat(cells[target]),
    temp: parseFloat(cells[temp]),
    power: Number(cells[power]) || 0,
    energyKwh: cells[energy] === '' ? null : Number(cells[energy]),
    isWaiting: cells[waiting] === '1',
  })).filter(row => Number.isFinite(row.time));
  if (rows.length === 0) throw new Error(DAMAGED);
  return rows;
}

/** Waits closer together than this are listed as one */
const MERGE_TIME = 300;
const MIN_WAIT = 60;

function findWaits(rows: LogRow[]): LogEvent[] {
  const waits: { from: number; to: number; total: number }[] = [];
  for (let i = 1; i < rows.length; i++) {
    if (!rows[i].isWaiting || rows[i].event === 'resume') continue;
    const from = rows[i - 1].time;
    const to = rows[i].time;
    const last = waits[waits.length - 1];
    if (last && from - last.to < MERGE_TIME) {
      last.to = to;
      last.total += to - from;
    } else {
      waits.push({ from, to, total: to - from });
    }
  }
  return waits.filter(wait => wait.total >= MIN_WAIT)
    .map(wait => ({ time: wait.from, temp: null, text: `Catching up to the profile. Added ${formatDuration(wait.total)}` }));
}

function describe(rows: LogRow[], i: number): LogEvent | null {
  const { time, event, segment, target } = rows[i];
  const at = (text: string, temp: number | null = null) => ({ time, temp, text });
  if (event.startsWith('fault')) return at(`Stopped by fault ${event.slice(6)}`);
  switch (event) {
    case 'start': return segment === 0 ? at('Started holding {temp}', target) : at(`Started at step ${segment}`);
    case 'resume': return segment === 0 ? at('Resumed') : at(`Resumed at step ${segment}`);
    case 'segment': return at(`Step ${segment}`);
    case 'jump': return at(`Jumped to step ${segment}`);
    case 'lid open': return at('Paused: the lid was opened');
    case 'stop': return at('Stopped');
    case 'completed': return at('Completed');
    default: return null;
  }
}

/** When a step reached its target and began to hold it. Only known once the step is over */
function findDwells(rows: LogRow[]): LogEvent[] {
  const events: LogEvent[] = [];
  let first = 0;
  for (let i = 1; i <= rows.length; i++) {
    const isOver = i < rows.length && (rows[i].event === 'segment' || rows[i].event === 'completed');
    const isEnd = i === rows.length || ['segment', 'jump', 'completed'].includes(rows[i].event);
    if (!isEnd) continue;
    const { target } = rows[i - 1];
    let reached = i - 1;
    while (reached > first && rows[reached - 1].target === target) reached--;
    if (isOver && rows[first].segment > 0 && i - reached >= 2 && reached > first) {
      events.push({ time: rows[reached].time, temp: target, text: 'Holding {temp}' });
    }
    first = i;
  }
  return events;
}

export function summarize(rows: LogRow[]): LogSummary {
  const last = rows[rows.length - 1];
  const temps = rows.map(row => row.temp).filter(Number.isFinite);
  const energies = rows.map(row => row.energyKwh).filter(energy => energy !== null);
  const isEnd = last.event === 'stop' || last.event === 'completed' || last.event === 'lid open' || last.event.startsWith('fault');
  const events = [...rows.map((_, i) => describe(rows, i)).filter(event => event !== null), ...findDwells(rows), ...findWaits(rows)];
  return {
    isManual: rows[0].segment === 0,
    end: isEnd ? last.event : '',
    highest: temps.reduce((highest, temp) => Math.max(highest, temp), -Infinity),
    energyKwh: energies.length ? energies[energies.length - 1] : null,
    duration: last.time - rows[0].time,
    events: events.sort((a, b) => a.time - b.time),
  };
}
