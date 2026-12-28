// Profile preview charts

import { previewCharts, previewCache, ws } from '../state.js';
import { getErrorMessage, formatPreviewTimeLabel, cssEscape, NOT_CONNECTED } from '../utils.js';
import { say } from '../equipment.js';
import { formatTick, getTempTicks, getUnit, onUnitChange } from '../units.js';
import { COLORS, onColorChange } from './colors.js';
import { buildCurve, parseProfile } from '../profile.js';
import {
  encodeGetProfileRequest,
  sendRequest,
  DecodedProfileContentResponse,
} from '../flatbuffers.js';


onColorChange(() => previewCharts.forEach(preview => preview.redraw(false, false)));
onUnitChange(() => previewCharts.forEach(preview => preview.redraw(false, true)));

declare const uPlot: typeof import('../types/uplot');

export async function fetchProfileContent(name: string): Promise<string> {
  if (previewCache.has(name)) {
    return previewCache.get(name) as string;
  }
  if (!ws || ws.readyState !== WebSocket.OPEN) {
    throw new Error(say(NOT_CONNECTED));
  }
  const resp = await sendRequest(ws, encodeGetProfileRequest(name)) as DecodedProfileContentResponse;
  previewCache.set(name, resp.content);
  return resp.content;
}

export function buildProfilePreviewData(content: string): [number[], number[]] | null {
  try {
    const { minutes, temps } = buildCurve(parseProfile(content));
    return [minutes, temps];
  } catch {
    return null;
  }
}

export async function showProfilePreview(name: string, container?: HTMLElement) {
  if (!container) return;
  container.innerHTML = '<div class="preview-loading">Loading preview…</div>';
  const width = container.clientWidth || 320;
  try {
    const content = await fetchProfileContent(name);
    const data = buildProfilePreviewData(content);
    if (!data) {
      container.innerHTML = '<div class="preview-error">Unable to render preview</div>';
      return;
    }
    container.innerHTML = '';
    const baseMs = Date.now();
    const opts = {
      width,
      height: 160,
      scales: {
        x: { time: false },
        y: { auto: true },
      },
      axes: [
        {
          stroke: () => COLORS.text,
          grid: { stroke: () => COLORS.grid, width: 1 },
          ticks: { stroke: () => COLORS.grid },
          values: (_: unknown, vals: number[]) => vals.map(v => formatPreviewTimeLabel(baseMs, v)),
          space: 80,
          label: 'Time',
        },
        {
          stroke: () => COLORS.text,
          grid: { stroke: () => COLORS.grid, width: 1 },
          ticks: { stroke: () => COLORS.grid },
          splits: (_u: unknown, _axis: number, min: number, max: number, step: number) => getTempTicks(min, max, step),
          values: (_: unknown, vals: number[]) => vals.map(v => `${formatTick(v)}°${getUnit()}`),
          size: 70,
        },
      ],
      series: [
        {},
        {
          label: 'Target',
          stroke: () => COLORS.plan,
          width: 2.5,
          dash: [8, 6],
          points: { show: false },
        },
      ],
      cursor: { show: false },
      legend: { show: false },
    };
    const existingChart = previewCharts.get(name);
    if (existingChart) {
      existingChart.destroy();
    }
    const chartInstance = new uPlot(opts, data, container);
    previewCharts.set(name, chartInstance);
  } catch (err) {
    container.innerHTML = `<div class="preview-error">${getErrorMessage(err)}</div>`;
  }
}

export async function togglePreview(button: HTMLButtonElement | null) {
  if (!button) return;
  const name = button.dataset.profile;
  if (!name) return;
  const selector = `tr[data-preview="${cssEscape(name)}"]`;
  const row = document.querySelector<HTMLTableRowElement>(selector);
  if (!row) return;
  const descRow = document.querySelector<HTMLTableRowElement>(`tr[data-description="${cssEscape(name)}"]`);
  const isOpen = !row.hidden;
  if (isOpen) {
    row.hidden = true;
    if (descRow) descRow.hidden = true;
    updatePreviewButtonLabels(name, false);
    return;
  }
  row.hidden = false;
  if (descRow) descRow.hidden = false;
  updatePreviewButtonLabels(name, true);
  const container = row.querySelector<HTMLElement>('.profile-preview-chart');
  await showProfilePreview(name, container || undefined);
}

function updatePreviewButtonLabels(name: string, open: boolean) {
  document.querySelectorAll<HTMLButtonElement>(`button[data-profile="${cssEscape(name)}"]`).forEach(btn => {
    const action = btn.dataset.previewAction;
    if (action === 'toggle') {
      btn.textContent = open ? 'Hide Preview' : 'Preview';
    } else if (action === 'close') {
      btn.textContent = 'Close';
    }
  });
}

