import { language, put } from './locale.js';

const panels = {
  tiles: () => import('./tile-lab.js').then(m => m.mountTiles),
  shuffle: () => import('./shuffle.js').then(m => m.mountShuffle),
  residual: () => import('./residual-lab.js').then(m => m.mountResidual),
};
const mounted = new Map();
let selected;

async function render(name) {
  const host = document.getElementById(name + 'Lab');
  const old = mounted.get(name);
  if (old?.lang === language) return;
  if (old?.handle?.setLanguage) {
    old.handle.setLanguage(language);
    old.lang = language;
    return;
  }
  old?.handle?.dispose?.();
  const slot = document.createElement('div');
  host.replaceChildren(slot);
  const entry = {lang: language};
  mounted.set(name,entry);
  try {
    const mount = await panels[name]();
    if (mounted.get(name) !== entry) return;
    const handle = await mount(slot, entry.lang);
    if (mounted.get(name) === entry) entry.handle = handle;
    else handle?.dispose?.();
  } catch (error) {
    if (mounted.get(name) !== entry) return;
    const message = document.createElement('p'), retry = document.createElement('button');
    put(message, 'This experiment could not load.');
    put(retry, 'Retry');
    retry.className = 'tool';
    retry.onclick = () => { mounted.delete(name); void render(name); };
    slot.replaceChildren(message,retry);
    console.error(error);
  }
}
export function selectLab(name) {
  selected = name;
  for (const key of Object.keys(panels)) {
    document.getElementById(key + 'Lab').hidden = key !== name;
    document.getElementById(key + 'Tab').setAttribute('aria-pressed',key === name);
  }
  void render(name);
}
export function changeLabLanguage() {
  // Localize visited panels as well, including those currently off screen.
  for (const name of mounted.keys()) void render(name);
  if (!mounted.has(selected)) void render(selected);
}
