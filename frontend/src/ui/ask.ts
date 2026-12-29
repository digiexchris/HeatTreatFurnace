// Questions and errors, shown in the page

import { escapeHtml } from '../utils.js';

const get = (id: string) => document.getElementById(id)!;

/** Keeps the question inside the page area, clear of the header and its Stop button */
function place() {
  const area = document.querySelector('.content')!.getBoundingClientRect();
  const { style } = get('ask');
  style.inset = `${area.top}px ${window.innerWidth - area.right}px ${window.innerHeight - area.bottom}px ${area.left}px`;
  style.maxWidth = `${area.width - 16}px`;
  style.maxHeight = `${area.height - 16}px`;
}

let cancelLast = () => {};

/** Resolves to true if they choose the action, or false for Cancel, Escape, or another page. Stop still works meanwhile */
export function ask(title: string, message: string, action: string, isDanger = false): Promise<boolean> {
  cancelLast();
  const dialog = get('ask') as HTMLDialogElement;
  const before = document.activeElement as HTMLElement | null;
  const behind = document.querySelectorAll<HTMLElement>('.content, .nav');
  get('askTitle').textContent = title;
  get('askMessage').textContent = message;
  get('askYes').textContent = action;
  get('askYes').classList.toggle('danger', isDanger);
  get('askYes').classList.toggle('primary', !isDanger);
  return new Promise(resolve => {
    const finish = (isAgreed: boolean) => {
      document.removeEventListener('keydown', onKey);
      window.removeEventListener('hashchange', cancel);
      sizes.disconnect();
      cancelLast = () => {};
      behind.forEach(el => { el.inert = false; });
      get('askCover').hidden = true;
      dialog.close();
      before?.focus();
      resolve(isAgreed);
    };
    const sizes = new ResizeObserver(place);
    const cancel = () => finish(false);
    const onKey = (event: KeyboardEvent) => {
      if (event.key === 'Escape') cancel();
    };
    cancelLast = cancel;
    document.addEventListener('keydown', onKey);
    window.addEventListener('hashchange', cancel);
    get('askYes').onclick = () => finish(true);
    get('askNo').onclick = cancel;
    // Not showModal, which would cover the header and its Stop button
    behind.forEach(el => { el.inert = true; });
    get('askCover').hidden = false;
    place();
    sizes.observe(document.querySelector('.content')!);
    dialog.show();
  });
}

/** Shows an error at the top of a page, or removes it if there's no title */
export function showError(id: string, title: string, message = '') {
  get(id).innerHTML = title && `<div class="notice bad"><b>${escapeHtml(title)}</b><span>${escapeHtml(message)}</span></div>`;
}
