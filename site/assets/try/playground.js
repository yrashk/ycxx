// ycxx.org/try/ (#1990): boots the playground's Linux in the page with unkernel and gives each
// terminal window of wm.js a pty in it. The page's #playground element carries the settings:
//   data-unkernel  the SDK's browser entry (web.mjs, with unkernel.wasm beside it)
//   data-distro    the root image (an erofs image unkernel reads lazily by range requests)
//   data-memory    guest memory in MiB (default 1024)
// Copy buttons ([data-copy]) copy a command; run buttons ([data-run]) type it into the focused terminal.

import { WindowManager } from './wm.js';

const root = document.getElementById('playground');
const overlay = document.getElementById('pg-boot');
const say = (html, state) => {
  if (!overlay) return;
  overlay.querySelector('.pg-boot-msg').innerHTML = html;
  if (state) overlay.dataset.state = state;
};
const bar = (fraction) => overlay && overlay.style.setProperty('--p', String(Math.max(0, Math.min(1, fraction))));

let vmReady;
const vm = new Promise((resolve, reject) => { vmReady = { resolve, reject }; });
vm.catch(() => {});

const wm = new WindowManager(root.querySelector('.pg-root'), {
  spawn: async ({ cols, rows }) => (await vm).spawn(undefined, undefined, { cols, rows, env: { YCXX_PLAYGROUND: '1' } }),
});
window.playground = wm;

async function boot() {
  const sdk = await import(root.dataset.unkernel);
  const support = await sdk.checkSupport();
  if (!support.ok) {
    say(`<strong>This browser can't run the playground.</strong> ${support.problems.map((p) => `<span>${p}</span>`).join(' ')}
      It needs WebAssembly JSPI: Chrome or Edge 137+, Firefox 153+, Safari 27+.`, 'error');
    throw new Error('unsupported');
  }
  const t0 = performance.now();
  say('Downloading the kernel…', 'boot');
  const instance = await sdk.createKernel({
    distro: new URL(root.dataset.distro, location.href).href,
    memoryMiB: Number(root.dataset.memory) || 1024,
    onProgress: (p) => {
      if (p.stage === 'download' && p.total) { bar(0.7 * p.loaded / p.total); say(`Downloading the kernel… ${(p.loaded / 1048576).toFixed(1)} of ${(p.total / 1048576).toFixed(1)} MB`); }
      else if (p.stage === 'compile' || p.stage === 'compiled') { bar(0.75); say('Compiling the kernel…'); }
      else if (p.stage === 'instantiate' || p.stage === 'memory') { bar(0.85); say('Starting…'); }
      else if (p.stage === 'start') { bar(0.95); say('Booting Linux…'); }
    },
  });
  root.dataset.bootMs = String(Math.round(performance.now() - t0));
  bar(1);
  overlay?.classList.add('pg-gone');
  vmReady.resolve(instance);
  instance.exited?.then?.((e) => say(`The machine stopped (${e && e.reason || 'exit'}). Reload the page to start it again.`, 'error'));
  return instance;
}

boot().catch((err) => {
  vmReady.reject(err);
  if (String(err && err.message) !== 'unsupported') say(`<strong>The machine did not start.</strong> ${String(err && err.message || err)}`, 'error');
});
wm.start(1);

// Copy and run buttons beside the guide's commands.
document.addEventListener('click', async (e) => {
  const b = e.target.closest('[data-copy],[data-run]');
  if (!b) return;
  const text = b.closest('.cmd')?.querySelector('code')?.textContent ?? '';
  if (b.hasAttribute('data-run')) {
    root.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
    await wm.paste(text, { run: true });
  } else {
    try { await navigator.clipboard.writeText(text); } catch { return; }
  }
  b.classList.add('done');
  setTimeout(() => b.classList.remove('done'), 1200);
});
