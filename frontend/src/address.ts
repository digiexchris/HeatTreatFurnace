// Which furnace to connect to, remembered by this browser

const KEY = 'furnaceAddress';

/** Empty if it's the furnace that this page came from */
export function getSavedAddress(): string {
  return window.localStorage.getItem(KEY) || '';
}

export function getAddress(): string {
  return getSavedAddress() || window.location.host;
}

export function saveAddress(address: string) {
  if (address === window.location.host) window.localStorage.removeItem(KEY);
  else window.localStorage.setItem(KEY, address);
}

/** The host and port of an address, which can be pasted with http:// and a path. Null if it isn't one */
export function parseAddress(text: string): string | null {
  const host = text.trim().replace(/^[a-z]+:\/\//i, '').replace(/[/?#].*$/, '');
  if (!host || /[\s@\\%]/.test(host)) return null;
  try {
    return new URL(`http://${host}`).host || null;
  } catch {
    return null;
  }
}
