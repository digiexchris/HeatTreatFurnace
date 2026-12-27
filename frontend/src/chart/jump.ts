// Choosing where in the profile to go, on the chart or from a list

import { chart, chartData, profileCurve, state, isOnline } from '../state.js';
import { isActive } from '../types/state.js';
import { formatDuration, formatTimeLabel } from '../utils.js';
import { say } from '../equipment.js';
import { convertText, formatDegrees, formatTemp, getUnit, onUnitChange } from '../units.js';
import { formatNumber, fromCelsius, toCelsius } from '../profile.js';
import { sendCommand } from '../commands.js';
import { describeJump, describePlace, describeStep, findPasses, findStep, getLength, getTempAt } from './plan.js';
import { canJump, getTimeline, resetZoom } from './dashboard.js';

/** Close enough to a corner of the profile to mean it */
const SNAP_PX = 8;
/** The box opens under the pointer, so a double-click mustn't press one of its buttons */
const GUARD_MS = 500;

let hoverX: number | null = null;
let keyPlace: number | null = null;
let menuPlace: number | null = null;
let menuProfile = '';
let openedAt = 0;

const get = (id: string) => document.getElementById(id) as HTMLElement;

function setText(id: string, text: string) {
  const el = get(id);
  if (el.textContent !== text) el.textContent = text;
}

/** Where a run would carry on from, or start */
function getCurrentPlace(): number {
  if (isActive(state)) return state.place_s;
  return state.stopped_place_s ?? 0;
}

/** Where Start would begin. A completed profile starts again */
function getStartPlace(): number {
  return state.profile_state === 4 ? 0 : state.place_s;
}

/** The part of the chart inside the axes, relative to the box around the chart */
function getPlot(): { left: number; top: number; width: number; height: number; x: number; y: number } | null {
  const over = chart?.root.querySelector<HTMLElement>('.u-over');
  if (!over) return null;
  const rect = over.getBoundingClientRect();
  const wrapper = get('chartWrapper').getBoundingClientRect();
  return { left: rect.left - wrapper.left, top: rect.top - wrapper.top, width: rect.width, height: rect.height, x: rect.left, y: rect.top };
}

function findPlaceAt(x: number): number | null {
  const timeline = getTimeline();
  if (!chart || !timeline || !profileCurve) return null;
  const last = getLength(profileCurve) - 1;
  const corner = timeline.getCorners().find(({ time }) => Math.abs(chart!.valToPos(time, 'x') - x) <= SNAP_PX);
  if (corner) return Math.min(last, corner.place);
  const place = timeline.getPlace(chart.posToVal(x, 'x'));
  return place === null ? null : Math.min(last, Math.round(place / 60) * 60);
}

function showLine(id: string, x: number) {
  const plot = getPlot();
  const line = get(id);
  line.hidden = !plot || x < 0 || x > plot.width;
  if (!plot) return;
  Object.assign(line.style, { left: `${plot.left + x - 1}px`, top: `${plot.top}px`, height: `${plot.height}px` });
}

function hideTip() {
  hoverX = null;
  keyPlace = null;
  get('chartTip').hidden = true;
  get('chartCursor').hidden = true;
}

function showTip() {
  const timeline = getTimeline();
  const plot = getPlot();
  if (!chart || !plot) return;
  let x = hoverX;
  let place = x === null ? null : findPlaceAt(x);
  if (keyPlace !== null && timeline) {
    place = keyPlace;
    x = chart.valToPos(timeline.getTime(place), 'x');
  }
  if (x === null) return;

  const time = keyPlace !== null && timeline ? timeline.getTime(keyPlace) : chart.posToVal(x, 'x');
  const lines = [formatTimeLabel(time)];
  if (place !== null && profileCurve) {
    lines.push(place > 0 ? `${formatDuration(place)} into the profile` : 'Start of the profile', `Profile ${formatTemp(getTempAt(profileCurve, place))}`);
  }
  const { timestamps } = chartData;
  const latest = timestamps[timestamps.length - 1];
  if (latest !== undefined && time >= timestamps[0] - 60 && time <= latest + 60) {
    let i = timestamps.findIndex(recorded => recorded >= time);
    if (i < 0) i = timestamps.length - 1;
    const target = chartData.targets[i];
    if (place === null && target !== null) lines.push(`Target ${formatTemp(target)}`);
    lines.push(`${say('Furnace')} ${formatTemp(chartData.kilnTemps[i])}`, `Case ${formatTemp(chartData.caseTemps[i])}`, `Power ${Math.round(chartData.powers[i])}%`);
    if (chartData.waiting[i]) lines.push('Catching up to profile');
    if (chartData.lidOpen[i]) lines.push('Lid open');
  }
  if (place !== null && canJump()) lines.push(keyPlace === null ? 'Click for options' : 'Press Enter for options');

  const tip = get('chartTip');
  tip.replaceChildren(...lines.map((line, i) => {
    const row = document.createElement(i ? 'div' : 'b');
    row.textContent = line;
    return row;
  }));
  // Only read out when it's moved with the keyboard
  tip.setAttribute('aria-live', keyPlace === null ? 'off' : 'polite');
  tip.hidden = false;
  showLine('chartCursor', x);
  const at = plot.left + x;
  const left = x > plot.width / 2 ? at - tip.offsetWidth - 14 : at + 14;
  tip.style.left = `${Math.min(get('chartWrapper').clientWidth - tip.offsetWidth, Math.max(0, left))}px`;
}

function closeMenu(isFocusReturned = false) {
  if (menuPlace === null) return;
  menuPlace = null;
  get('jumpMenu').hidden = true;
  get('chartPin').hidden = true;
  if (isFocusReturned) get('chartContainer').focus({ preventScroll: true });
}

function fillMenu(place: number) {
  if (!profileCurve) return;
  const step = findStep(profileCurve, place);
  const { heatBy, notes } = describeJump(profileCurve, place, getCurrentPlace(), state.kiln_temp);
  setText('jumpTitle', `${place > 0 ? `${formatDuration(place)} in` : 'Start'}, ${formatTemp(getTempAt(profileCurve, place))}`);
  setText('jumpStep', step ? `Step ${step.index + 1}, ${describeStep(step)}` : '');
  get('jumpHeat').hidden = heatBy === 0;
  setText('jumpHeatText', say(`The furnace will heat up by ${formatDegrees(heatBy)} at full power.`));
  setText('jumpNotes', notes.join(' '));
}

function openMenu(place: number, clientY: number) {
  const timeline = getTimeline();
  const plot = getPlot();
  if (!chart || !timeline || !plot || !canJump()) return;
  hideTip();
  menuPlace = place;
  menuProfile = state.profile_name ?? '';
  openedAt = performance.now();
  fillMenu(place);

  const menu = get('jumpMenu');
  menu.hidden = false;
  const x = chart.valToPos(timeline.getTime(place), 'x');
  showLine('chartPin', x);
  const wrapper = get('chartWrapper').getBoundingClientRect();
  menu.style.left = `${Math.min(wrapper.width - menu.offsetWidth, Math.max(0, plot.left + x - menu.offsetWidth / 2))}px`;

  // Cancel goes under the pointer. Near the top of the page the box moves down, so the pointer is over its text instead
  const cancel = get('jumpCancelBtn');
  const offset = cancel.offsetTop + cancel.offsetHeight / 2;
  const visibleTop = document.querySelector('.content')?.getBoundingClientRect().top ?? 0;
  menu.style.top = `${Math.max(visibleTop + 4, clientY - offset) - wrapper.top}px`;
  cancel.focus({ preventScroll: true });
}

/** From the list: the same box, at its point on the chart */
function openMenuOnChart(place: number) {
  const timeline = getTimeline();
  if (!chart || !timeline) return;
  const time = timeline.getTime(place);
  if (time < chart.scales.x.min || time > chart.scales.x.max) resetZoom();
  get('chartWrapper').scrollIntoView({ block: 'center' });
  const plot = getPlot();
  if (plot) openMenu(place, plot.y + plot.height * 0.7);
}

function movePlace(direction: number) {
  const timeline = getTimeline();
  if (!timeline || !profileCurve) return;
  const last = getLength(profileCurve) - 1;
  const step = Math.max(60, Math.round(last / 60 / 60) * 60);
  const from = keyPlace ?? getStartPlace();
  const to = Math.min(last, Math.max(0, from + direction * step));
  // Stop at each corner on the way
  const corners = timeline.getCorners().map(({ place }) => Math.min(last, place)).filter(place => (place - from) * direction > 0 && (to - place) * direction > 0);
  keyPlace = corners.length ? (direction > 0 ? Math.min(...corners) : Math.max(...corners)) : to;
  hoverX = null;
  showTip();
}

/** After a new uPlot is made. The rest of the listeners are set once, in initJump */
export function setupChartPicking(container: HTMLElement) {
  const over = container.querySelector<HTMLElement>('.u-over');
  if (!over) return;
  let pressedX: number | null = null;
  over.addEventListener('mousemove', event => {
    keyPlace = null;
    hoverX = event.clientX - over.getBoundingClientRect().left;
    if (menuPlace === null) showTip();
  });
  over.addEventListener('mouseleave', hideTip);
  // Dragging zooms, so only a press and release in one place is a click
  over.addEventListener('mousedown', event => { pressedX = event.clientX; }, true);
  const pick = (event: MouseEvent) => {
    const place = findPlaceAt(event.clientX - over.getBoundingClientRect().left);
    if (place === null || !canJump()) return;
    event.preventDefault();
    event.stopPropagation();
    openMenu(place, event.clientY);
  };
  over.addEventListener('click', event => {
    if (menuPlace !== null) closeMenu();
    else if (pressedX === null || Math.abs(event.clientX - pressedX) < 4) pick(event);
  });
  over.addEventListener('contextmenu', pick);
}

function showPasses() {
  const list = get('jumpPasses');
  const value = (get('jumpTemp') as HTMLInputElement).value;
  const key = `${state.profile_name}|${value}${getUnit()}|${profileCurve?.durationMinutes}`;
  if (list.dataset.key === key) return;
  list.dataset.key = key;
  const temp = toCelsius(parseFloat(value), getUnit());
  const passes = profileCurve && !Number.isNaN(temp) ? findPasses(profileCurve, temp) : [];
  if (!passes.length) {
    list.textContent = Number.isNaN(temp) ? 'Enter a temperature.' : 'The profile never reaches this temperature.';
    return;
  }
  list.replaceChildren(...passes.map(({ place, isHeating }) => {
    const button = document.createElement('button');
    button.className = 'big';
    button.textContent = `${place > 0 ? `${formatDuration(place)} in` : 'At the start'}, while ${isHeating ? 'heating' : 'cooling'}`;
    button.addEventListener('click', event => { event.stopPropagation(); openMenuOnChart(place); });
    return button;
  }));
}

export function initJump() {
  const container = get('chartContainer');
  container.addEventListener('keydown', event => {
    if (!canJump()) return;
    if (event.key === 'ArrowLeft' || event.key === 'ArrowRight') {
      event.preventDefault();
      movePlace(event.key === 'ArrowRight' ? 1 : -1);
    } else if (event.key === 'Enter' && keyPlace !== null) {
      event.preventDefault();
      openMenuOnChart(keyPlace);
    }
  });
  container.addEventListener('blur', () => { if (keyPlace !== null) hideTip(); });

  get('jumpCancelBtn').addEventListener('click', () => {
    if (performance.now() - openedAt >= GUARD_MS) closeMenu(true);
  });
  get('jumpBtn').addEventListener('click', () => {
    if (menuPlace === null || performance.now() - openedAt < GUARD_MS) return;
    sendCommand('jump', { seconds: Math.round(menuPlace) });
    closeMenu(true);
  });
  document.addEventListener('keydown', event => { if (event.key === 'Escape') closeMenu(true); });
  document.addEventListener('click', event => {
    if (!(event.target as HTMLElement).closest('#jumpMenu, #chartContainer')) closeMenu();
  });

  get('jumpOpenBtn').addEventListener('click', () => {
    const list = get('jumpList');
    list.hidden = !list.hidden;
    if (!list.hidden) (get('jumpTemp') as HTMLInputElement).value = formatNumber(fromCelsius(state.kiln_temp, getUnit()), 0);
    updateJump();
  });
  get('jumpTemp').addEventListener('input', showPasses);
  onUnitChange(before => {
    const input = get('jumpTemp') as HTMLInputElement;
    input.value = convertText(input.value, before);
    updateJump();
    refreshJump();
  });
  get('jumpStopped').addEventListener('click', event => {
    event.stopPropagation();
    if (state.stopped_place_s !== null) openMenuOnChart(state.stopped_place_s);
  });
  get('jumpBeginning').addEventListener('click', event => { event.stopPropagation(); openMenuOnChart(0); });
}

/** When the chart moves under the pointer or the open box */
export function refreshJump() {
  const timeline = getTimeline();
  if (menuPlace !== null) {
    if (!chart || !timeline || !canJump() || menuProfile !== state.profile_name) closeMenu();
    else {
      showLine('chartPin', chart.valToPos(timeline.getTime(menuPlace), 'x'));
      fillMenu(menuPlace);
    }
  } else if (hoverX !== null || keyPlace !== null) {
    if (keyPlace !== null && !timeline) hideTip();
    else showTip();
  }
}

/** The start point beside Start, and the list of others */
export function updateJump() {
  const isShown = isOnline && canJump() && profileCurve !== null;
  get('startPoint').hidden = !isShown;
  if (!isShown || !profileCurve) {
    closeMenu();
    return;
  }

  const isRun = isActive(state);
  const start = getStartPlace();
  get('startPlace').hidden = isRun;
  get('startNotes').hidden = isRun;
  if (!isRun) {
    const isStopped = state.stopped_place_s === start && start > 0;
    const { heatBy, notes } = describeJump(profileCurve, start, getCurrentPlace(), state.kiln_temp);
    setText('startPlace', `Starts ${isStopped ? 'where it stopped, ' : start > 0 ? '' : 'at '}${describePlace(profileCurve, start)}`);
    setText('startNotes', [heatBy ? say(`The furnace heats up by ${formatDegrees(heatBy)} first, as fast as it can.`) : '', ...notes].filter(Boolean).join(' '));
  }

  const isOpen = !get('jumpList').hidden;
  get('jumpOpenBtn').setAttribute('aria-expanded', String(isOpen));
  setText('jumpOpenBtn', isOpen ? 'Close' : 'Jump to Another Point');
  get('jumpStopped').hidden = isRun || state.stopped_place_s === null;
  if (state.stopped_place_s !== null) setText('jumpStopped', `Where it stopped, ${describePlace(profileCurve, state.stopped_place_s)}`);
  if (isOpen) showPasses();
}
