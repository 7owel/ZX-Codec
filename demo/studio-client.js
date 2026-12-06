// The studio and experiments share one Wasm memory and one serialized decoder.
const worker = new Worker(new URL('./worker.js',import.meta.url), {type:'module'});
const pending = new Map();
let id = 0, stopped, activeValid = false;

worker.onmessage = ({data}) => {
  const task = pending.get(data.id);
  if (!task) return;
  pending.delete(data.id);
  if (data.error) {
    if (data.activeCleared) activeValid = false;
    const error = new Error(data.error);
    if (data.activeCleared || !activeValid) error.activeCleared = true;
    task.reject(error);
  } else {
    if (task.type === 'open') activeValid = true;
    task.resolve(data.result);
  }
};
worker.onerror = () => {
  activeValid = false;
  stopped = new Error('The local codec worker stopped. Reload ZX Studio to reopen it.');
  stopped.activeCleared = true;
  for (const task of pending.values()) task.reject(stopped);
  pending.clear();
  window.dispatchEvent(new CustomEvent('studio-worker-error', {detail:stopped}));
};

export function call(type, data = {}, transfer = []) {
  if (stopped) return Promise.reject(stopped);
  const token = ++id;
  return new Promise((resolve,reject) => {
    pending.set(token,{resolve,reject,type});
    worker.postMessage({id:token,type,...data},transfer);
  });
}
