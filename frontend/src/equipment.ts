// What the page calls the equipment. Everything is written for a furnace, without "a" before it, then changed by say()

const NAMES = ['furnace', 'kiln', 'oven'];
const KEY = 'equipmentType';

// The furnace says which, so this is only for the time before it connects
function getSaved(): string {
  try {
    return NAMES[Number(window.localStorage.getItem(KEY))] ?? NAMES[0];
  } catch {
    return NAMES[0];
  }
}

let name = getSaved();

/** Never give this text that the user typed */
export function say(text: string): string {
  if (name === NAMES[0]) return text;
  return text.replace(/furnace/g, name).replace(/Furnace/g, name[0].toUpperCase() + name.slice(1));
}

const fixedTexts: { text: string; set: (text: string) => void }[] = [];

function showFixedTexts() {
  fixedTexts.forEach(({ text, set }) => set(say(text)));
}

/** Find what's written in the page itself. Call before anything is added to it */
export function initEquipment() {
  const { title } = document;
  fixedTexts.push({ text: title, set: text => { document.title = text; } });
  // The About page names all three
  const isFixed = (element: Element | null) => element !== null && !element.closest('#view-about, script, style');
  const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  while (walker.nextNode()) {
    const node = walker.currentNode;
    const text = node.nodeValue ?? '';
    if (/furnace/i.test(text) && isFixed(node.parentElement)) fixedTexts.push({ text, set: value => { node.nodeValue = value; } });
  }
  document.body.querySelectorAll('[title], [aria-label], [placeholder]').forEach(element => {
    for (const attribute of ['title', 'aria-label', 'placeholder']) {
      const text = element.getAttribute(attribute) ?? '';
      if (/furnace/i.test(text) && isFixed(element)) fixedTexts.push({ text, set: value => element.setAttribute(attribute, value) });
    }
  });
  showFixedTexts();
}

/** Returns whether it has changed */
export function setEquipment(type: number): boolean {
  if ((NAMES[type] ?? NAMES[0]) === name) return false;
  name = NAMES[type] ?? NAMES[0];
  window.localStorage.setItem(KEY, String(type));
  showFixedTexts();
  return true;
}
