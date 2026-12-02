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

// The terminals: Ghostty's emulator (ghostty-web, WebAssembly) by default, xterm.js with ?term=xterm
// or where Ghostty's module does not start.
async function engine() {
  // A canvas does not make the browser load a web font, and Ghostty measures its cells once, when a
  // terminal opens: load the terminal font (regular and bold) first, or wait no longer than 3 s.
  const font = getComputedStyle(root.querySelector('.pg-root')).getPropertyValue('--t-font').trim();
  if (font && document.fonts) {
    await Promise.race([
      Promise.all([document.fonts.load(`13px ${font}`), document.fonts.load(`bold 13px ${font}`)]).catch(() => {}),
      new Promise((resolve) => setTimeout(resolve, 3000)),
    ]);
  }
  if (new URLSearchParams(location.search).get('term') !== 'xterm') {
    try {
      const g = await import('../vendor/ghostty/ghostty-web.js');
      await g.init();
      root.dataset.term = 'ghostty';
      return { Terminal: g.Terminal, FitAddon: g.FitAddon, handlerBlocks: true, wantsText: true, wholeCells: true };
    } catch (err) {
      console.warn('ghostty-web did not start; using xterm.js', err);
    }
  }
  const [x, f] = await Promise.all([import('../vendor/xterm/xterm.mjs'), import('../vendor/xterm/addon-fit.mjs')]);
  root.dataset.term = 'xterm';
  return { Terminal: x.Terminal, FitAddon: f.FitAddon };
}

const wm = new WindowManager(root.querySelector('.pg-root'), {
  engine: await engine(),
  spawn: async ({ cols, rows }) => (await vm).spawn(undefined, undefined, { cols, rows, env: { YCXX_PLAYGROUND: '1' } }),
});
window.playground = wm;

async function boot() {
  const sdk = await import(new URL(root.dataset.unkernel, location.href).href);
  const support = await sdk.checkSupport();
  if (!support.ok) {
    say(`<strong>This browser can't run the playground.</strong> ${support.problems.map((p) => `<span>${p}</span>`).join(' ')}
      It needs WebAssembly JSPI: Chrome or Edge 137+, Firefox 153+, Safari 27+.`, 'error');
    throw new Error('unsupported');
  }
  const t0 = performance.now();
  say('Downloading the kernel…', 'boot');
  const options = (distro) => ({
    distro,
    // The visitor's changes, kept in this browser's storage between visits.
    disks: [{ kind: 'data', template: 'bundled' }],
    memoryMiB: Number(root.dataset.memory) || 1024,
    onProgress: (p) => {
      if (p.stage === 'download' && p.total) { bar(0.7 * p.loaded / p.total); say(`Downloading the kernel… ${(p.loaded / 1048576).toFixed(1)} of ${(p.total / 1048576).toFixed(1)} MB`); }
      else if (p.stage === 'compile' || p.stage === 'compiled') { bar(0.75); say('Compiling the kernel…'); }
      else if (p.stage === 'instantiate' || p.stage === 'memory') { bar(0.85); say('Starting…'); }
      else if (p.stage === 'start') { bar(0.95); say('Booting Linux…'); }
    },
  });
  const distro = new URL(root.dataset.distro, location.href);
  let instance;
  try {
    instance = await sdk.createKernel(options(distro.href));
  } catch (err) {
    // unkernel reads the image by byte ranges. A browser that holds the whole image in its cache
    // can answer a range request with the whole file (200, not 206), and unkernel then refuses
    // the server; GitHub Pages itself serves ranges. Once more past the browser's cache:
    if (!/range/i.test(String(err && err.message))) throw err;
    say('Starting again…');
    distro.searchParams.set('fresh', String(Date.now()));
    instance = await sdk.createKernel(options(distro.href));
  }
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

// Reset: forget the saved disk (unkernel keeps it in IndexedDB databases named kwdisk:…) and the
// window layout, then start again.
document.getElementById('pg-reset')?.addEventListener('click', async () => {
  if (!confirm('Discard every file you changed in the playground and start a fresh machine?')) return;
  try {
    const vmNow = await Promise.race([vm, new Promise((r) => setTimeout(() => r(null), 100))]);
    vmNow?.stop?.();
  } catch { /* not running */ }
  try {
    for (const db of (await indexedDB.databases?.()) || []) if (db.name && db.name.startsWith('kwdisk')) indexedDB.deleteDatabase(db.name);
  } catch { /* storage unavailable */ }
  try { localStorage.removeItem('ycxx-playground-layout'); } catch { /* storage unavailable */ }
  location.reload();
});

// Copy and run buttons beside the guide's commands.
document.addEventListener('click', async (e) => {
  const b = e.target.closest('[data-copy],[data-run]');
  if (!b) return;
  const text = b.closest('.cmd')?.querySelector('code')?.textContent ?? '';
  if (b.hasAttribute('data-run')) {
    // On a phone the playground covers the screen to show the result; elsewhere it scrolls into view.
    if (wm.narrow) wm.expand(true);
    else root.scrollIntoView({ behavior: 'smooth', block: 'center' });
    await wm.paste(text, { run: true });
  } else {
    try { await navigator.clipboard.writeText(text); } catch { return; }
  }
  b.classList.add('done');
  setTimeout(() => b.classList.remove('done'), 1200);
});
