// ycxx.org/try/ (#1990): boots the playground's Linux in the page with unkernel and gives each
// terminal window of wm.js a pty in it. The page's #playground element carries the settings:
//   data-unkernel  the SDK's browser entry (web.mjs, with unkernel.wasm beside it), under its version
//   data-distro    the root image (an erofs image unkernel reads lazily by range requests), named by
//                  its hash: a new image never shares the browser's cached ranges of an old one (#2641)
//   data-memory    guest memory in MiB (default 1024)
//   data-kernel-bytes  unkernel.wasm's size, for the download's progress (Pages serves it gzipped)
// Copy buttons ([data-copy]) copy a command; run buttons ([data-run]) type it into the focused terminal.

// wm.js and wasm-bridge.js with this module's own version (?v=, which covers all sibling files),
// so a browser never pairs one version of them with another from its cache (#2641).
const ver = new URL(import.meta.url).search;
const { WindowManager } = await import(`./wm.js${ver}`);
const { createWasmBridge, MOUNT_PATH } = await import(`./wasm-bridge.js${ver}`);
const { initSamplesBrowser } = await import(`./samples-browser.js${ver}`);

const root = document.getElementById('playground');
const overlay = document.getElementById('pg-boot');
const vmPill = document.getElementById('sb-vm-state');
let vmBooted = false;
const setVmPill = (text, state) => {
  if (!vmPill) return;
  vmPill.textContent = text;
  if (state) vmPill.dataset.state = state;
};
// The boot screen's step. A step that takes 2 seconds or more shows them ("… 4 seconds"), so that a slow
// connection (the image's first megabytes, say) never looks like a page that stopped.
let stepText = overlay?.querySelector('.pg-boot-msg')?.innerHTML ?? '', stepAt = performance.now();
const say = (html, state) => {
  const plain = html.replace(/<[^>]+>/g, ' ').replace(/\s+/g, ' ').trim();
  if (plain && (!vmBooted || state === 'error')) {
    setVmPill(plain.length > 48 ? plain.slice(0, 47) + '…' : plain, state || 'boot');
  }
  if (!overlay) return;
  if (html !== stepText) { stepText = html; stepAt = performance.now(); }
  overlay.querySelector('.pg-boot-msg').innerHTML = html;
  if (state) overlay.dataset.state = state;
};
const stepClock = setInterval(() => {
  if (!overlay || overlay.classList.contains('pg-gone') || overlay.dataset.state === 'error') { clearInterval(stepClock); return; }
  const s = Math.floor((performance.now() - stepAt) / 1000);
  if (s >= 2) overlay.querySelector('.pg-boot-msg').innerHTML = `${stepText}<span class="pg-boot-sec">${s} seconds</span>`;
}, 500);
const bar = (fraction) => overlay && overlay.style.setProperty('--p', String(Math.max(0, Math.min(1, fraction))));
// The boot screen's console: the last lines Linux printed, under the step the page names. Its
// milestones name the step once the kernel runs: the kernel's start, init, the disks, the shell.
const consoleLines = [];
let consolePartial = '';
const MILESTONES = [
  [/Run \/init as init process/, 'Starting init…', 0.9],
  [/EXT4-fs \(\w+\): mounted/, 'Mounting the disk…', 0.92],
  [/erofs .*mounted/, 'Mounting the image…', 0.94],
  [/^Welcome to /, 'Starting a shell…', 0.97],
];
function bootConsole(bytes) {
  if (!overlay || overlay.classList.contains('pg-gone')) return;
  const text = consolePartial + new TextDecoder().decode(bytes).replace(/\x1b\[[0-9;?]*[A-Za-z]/g, '').replace(/\r/g, '');
  const lines = text.split('\n');
  consolePartial = lines.pop();
  for (const raw of lines) {
    const line = raw.replace(/^\[\s*([0-9.]+)\]\s*/, (m, t) => `${Number(t).toFixed(2)}  `).trimEnd();
    if (!line) continue;
    consoleLines.push(line);
    const hit = MILESTONES.find(([re]) => re.test(raw.replace(/^\[[^\]]*\]\s*/, '')));
    if (hit) { say(hit[1]); bar(hit[2]); }
  }
  consoleLines.splice(0, Math.max(0, consoleLines.length - 6));
  const box = overlay.querySelector('.pg-boot-log');
  if (box) { box.textContent = consoleLines.join('\n'); box.hidden = false; }
}

let vmReady, bootMarks = null;
const vm = new Promise((resolve, reject) => { vmReady = { resolve, reject }; });
vm.then(() => { vmBooted = true; setVmPill('VM ready', 'ready'); }, () => setVmPill('VM unavailable', 'error'));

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
      // ghostty-web's Terminal.open() calls this.focus() unconditionally without preventScroll,
      // and ghostty-web 0.4.0 tracks mouse modes via hasMouseTracking() without emitting SGR
      // mouse reports on canvas clicks/wheel (#3685, #3688). Wrap Terminal to keep focus quiet
      // and bridge SGR mouse + wheel events whenever a TUI app enables mouse tracking.
      class QuietTerminal extends g.Terminal {
        open(parent) {
          this._suppressOpenFocus = true;
          try {
            const ret = super.open(parent);
            this._installQuietFocusAndMouse();
            return ret;
          } finally {
            this._suppressOpenFocus = false;
          }
        }
        focus() {
          if (this._suppressOpenFocus) return;
          if (this.isOpen && this.element) {
            this.element.focus({ preventScroll: true });
            setTimeout(() => { if (this.isOpen && this.element) this.element.focus({ preventScroll: true }); }, 0);
          }
        }
        _installQuietFocusAndMouse() {
          for (const el of [this.textarea, this.element]) {
            if (!el || el._ycxxQuietFocus) continue;
            const rawFocus = el.focus.bind(el);
            el.focus = (opts) => rawFocus(opts ?? { preventScroll: true });
            el._ycxxQuietFocus = true;
          }
          if (!this.canvas || this._ycxxMouseCleanup) return;

          const cellOf = (e) => {
            const rect = this.canvas.getBoundingClientRect();
            const m = this.renderer?.getMetrics?.();
            const cw = m?.width || (rect.width / Math.max(1, this.cols));
            const ch = m?.height || (rect.height / Math.max(1, this.rows));
            return {
              col: Math.max(1, Math.min(this.cols, Math.floor((e.clientX - rect.left) / cw) + 1)),
              row: Math.max(1, Math.min(this.rows, Math.floor((e.clientY - rect.top) / ch) + 1)),
            };
          };
          const modBits = (e) => (e.shiftKey ? 4 : 0) | (e.altKey ? 8 : 0) | (e.ctrlKey ? 16 : 0);
          const mouseActive = (e) => Boolean(this.isOpen && this.wasmTerm && !e.shiftKey && this.hasMouseTracking());
          const emitMouse = (btn, col, row, release) => {
            if (!this.dataEmitter || !this.wasmTerm) return;
            if (this.wasmTerm.getMode(1006, false)) {
              this.dataEmitter.fire(`\x1b[<${btn};${col};${row}${release ? 'm' : 'M'}`);
            } else if (col <= 223 && row <= 223) {
              const code = release ? 3 : btn;
              this.dataEmitter.fire(`\x1b[M${String.fromCharCode(32 + code, 32 + col, 32 + row)}`);
            }
          };

          let activeBtn = null;
          let lastCol = 0;
          let lastRow = 0;

          const onMouseDown = (e) => {
            if (!mouseActive(e) || e.button < 0 || e.button > 2) return;
            e.preventDefault();
            e.stopImmediatePropagation();
            this.textarea?.focus({ preventScroll: true });
            const { col, row } = cellOf(e);
            activeBtn = e.button;
            lastCol = col;
            lastRow = row;
            emitMouse(activeBtn | modBits(e), col, row, false);
          };
          const onMouseMove = (e) => {
            if (activeBtn === null || !this.isOpen || !this.wasmTerm) return;
            if (!this.wasmTerm.getMode(1002, false) && !this.wasmTerm.getMode(1003, false)) return;
            const { col, row } = cellOf(e);
            if (col === lastCol && row === lastRow) return;
            lastCol = col;
            lastRow = row;
            emitMouse((activeBtn + 32) | modBits(e), col, row, false);
          };
          const onMouseUp = (e) => {
            if (activeBtn === null) return;
            const btn = activeBtn;
            activeBtn = null;
            if (!this.isOpen || !this.wasmTerm) return;
            const { col, row } = cellOf(e);
            emitMouse(btn | modBits(e), col, row, true);
          };
          const onContextMenu = (e) => {
            if (mouseActive(e)) e.preventDefault();
          };

          this.canvas.addEventListener('mousedown', onMouseDown, true);
          this.canvas.addEventListener('contextmenu', onContextMenu, true);
          document.addEventListener('mousemove', onMouseMove);
          document.addEventListener('mouseup', onMouseUp);
          this.attachCustomWheelEventHandler?.((e) => {
            if (!mouseActive(e)) return false;
            const { col, row } = cellOf(e);
            const btn = (e.deltaY < 0 ? 64 : 65) | modBits(e);
            const steps = Math.max(1, Math.min(3, Math.round(Math.abs(e.deltaY) / 40) || 1));
            for (let i = 0; i < steps; i += 1) emitMouse(btn, col, row, false);
            return true;
          });
          this._ycxxMouseCleanup = () => {
            this.canvas?.removeEventListener('mousedown', onMouseDown, true);
            this.canvas?.removeEventListener('contextmenu', onContextMenu, true);
            document.removeEventListener('mousemove', onMouseMove);
            document.removeEventListener('mouseup', onMouseUp);
          };
        }
        dispose() {
          this._ycxxMouseCleanup?.();
          this._ycxxMouseCleanup = null;
          return super.dispose();
        }
      }
      return { Terminal: QuietTerminal, FitAddon: g.FitAddon, handlerBlocks: true, wantsText: true, wholeCells: true, keepClosedMemory: true, themeAtCreation: true };
    } catch (err) {
      console.warn('ghostty-web did not start; using xterm.js', err);
    }
  }
  const [x, f] = await Promise.all([import('../vendor/xterm/xterm.mjs'), import('../vendor/xterm/addon-fit.mjs')]);
  root.dataset.term = 'xterm';
  return { Terminal: x.Terminal, FitAddon: f.FitAddon };
}

const termEngine = await engine();
const wm = new WindowManager(root.querySelector('.pg-root'), {
  engine: termEngine,
  spawn: async ({ cols, rows }) => {
    // MC_SKIN: Midnight Commander's default skin draws with the terminal's 16 colours, and the
    // light palette's cyan on mc's blue was unreadable; this one keeps the terminal's background
    // and brings its own 256 colours, so it reads in both themes.
    const env = { YCXX_PLAYGROUND: '1', MC_SKIN: 'modarin256-defbg' };
    const pty = await (await vm).spawn(undefined, undefined, { cols, rows, env });
    if (bootMarks && !bootMarks.shell) {
      bootMarks.shell = performance.now();
      timing(bootMarks);
      bar(1);
      overlay?.classList.add('pg-gone');
      warm?.start();
    }
    return pty;
  },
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
  const browserFs = new sdk.MemoryFs();
  const bridge = createWasmBridge({
    panel: document.getElementById('pg-bridge'),
    getVm: () => vm,
    browserFs,
  });
  window.playgroundBridge = bridge;

  const t0 = performance.now();
  // Where the start-up's time goes, shown under the machine once it runs: the kernel's download
  // (from the browser's cache after the first visit), turning its WebAssembly into machine code,
  // and starting the machine. compileStreaming does the first two at once, so `compile` arrives
  // before the download's progress: the stage the page names follows the download.
  const marks = bootMarks = { start: t0 };
  const kernelBytes = Number(root.dataset.kernelBytes) || 0;
  const mb = (n) => (n / 1048576).toFixed(1);
  // The download is the kernel and the image's boot set at once, shown as one total. A stage the
  // machine reaches before both are in waits behind the count.
  const got = { kernel: 0, kernelTotal: kernelBytes, kernelDone: false, image: 0, imageTotal: 0, imageDone: false };
  let stage = null;
  const show = () => {
    if (got.kernelDone && got.imageDone) { if (stage) { bar(stage[1]); say(stage[0]); } return; }
    const total = (got.kernelDone ? got.kernel : Math.max(got.kernel, got.kernelTotal)) + got.imageTotal;
    const loaded = got.kernel + got.image;
    if (got.kernelTotal || got.kernelDone) {
      bar(0.7 * Math.min(1, loaded / Math.max(total, 1)));
      say(`Downloading the kernel and the image… ${mb(loaded)} of ${mb(total)} MB`);
    } else say(`Downloading the kernel and the image… ${mb(loaded)} MB`);
  };
  const reach = (text, fraction) => { stage = [text, fraction]; show(); };
  say('Downloading the kernel and the image…', 'boot');
  const options = (distro) => ({
    distro,
    // The visitor's changes, in memory only: every load starts from the template, and a saved
    // disk is never read (#2462).
    disks: [{ kind: 'data', template: 'bundled', mode: 'snapshot', snapshotLimit: -1 }],
    mounts: { [MOUNT_PATH]: browserFs },
    commands: bridge.commands,
    memoryMiB: Number(root.dataset.memory) || 1024,
    onProgress: (p) => {
      if (p.stage === 'download' && p.what === 'kernel') {
        got.kernel = p.loaded ?? got.kernel;
        if (p.total) got.kernelTotal = p.total;
        if (p.done) { marks.downloaded ??= performance.now(); got.kernel = p.loaded || p.total || got.kernelTotal; got.kernelDone = true; stage ??= ['Preparing the kernel…', 0.7]; }
        show();
      }
      else if (p.stage === 'compiled') { marks.compiled ??= performance.now(); reach('Opening the disks…', 0.78); }
      else if (p.stage === 'memory') reach(`Reserving ${p.mib} MiB of memory for the machine…`, 0.8);
      else if (p.stage === 'instantiate') reach('Loading the kernel into the machine…', 0.82);
      else if (p.stage === 'start') { marks.booting ??= performance.now(); reach('Booting Linux…', 0.85); }
    },
    onOutput: bootConsole,
  });
  const distro = new URL(root.dataset.distro, location.href);
  const bootSet = (loaded, total, done) => { got.image = loaded; got.imageTotal = total; got.imageDone = done; show(); };
  let disk;
  try {
    disk = await openImage(sdk, distro.href, bootSet);
  } catch (err) {
    // unkernel reads the image by byte ranges. A browser that holds the whole image in its cache
    // can answer a range request with the whole file (200, not 206), and unkernel then refuses
    // the server; GitHub Pages itself serves ranges. Once more past the browser's cache:
    if (!/range/i.test(String(err && err.message))) throw err;
    say('Starting again…');
    distro.searchParams.set('fresh', String(Date.now()));
    disk = await openImage(sdk, distro.href, bootSet);
  }
  const instance = await sdk.createKernel(options(disk));
  marks.ready = performance.now();
  root.dataset.bootMs = String(Math.round(marks.ready - t0));
  timing(marks);
  vmReady.resolve(instance);
  // Ensure ~/browser points to the shared /mnt/browser mount even on older images.
  instance.exec('/bin/sh', ['-c', '[ -e /home/user/browser ] || ln -s /mnt/browser /home/user/browser 2>/dev/null || true']).catch(() => {});
  // The boot screen stays until a terminal has its shell (or 20 s pass), showing Linux's boot.
  setTimeout(() => overlay?.classList.add('pg-gone'), 20000);
  instance.exited?.then?.((e) => say(`The machine stopped (${e && e.reason || 'exit'}). Reload the page to start it again.`, 'error'));
  return instance;
}

// The image, opened here rather than by createKernel so that the page fetches its two tiers
// itself. Its distro header (guest/lib/image.sh in unkernel) names the boot set, [0, prefetch),
// which a boot reads, and the warm set, [prefetch, background), which the guide's steps read
// (tools/site/playground/image/warm-files). Left to unkernel, the warm set downloads once the
// guest first reads in it, with no way to see or stop it. Here the boot set downloads at once,
// beside the kernel, and the warm set once a terminal has its shell, in pieces the visitor can
// pause or cancel. What a program reads before then is fetched as it reads it, either way.
// `progress(loaded, total, done)` follows the boot set: the disk fills it in 256 KiB chunks as the
// bytes arrive, and a one-byte read of each chunk settles when that chunk is in.
let warm = null;
async function openImage(sdk, url, progress) {
  const disk = await sdk.openDistroDisk(url, { prefetch: false });
  const head = new Uint8Array(Math.min(136, disk.size));
  await disk.read(0, [head]);
  const h = distroHeader(head, disk.size);
  if (h?.prefetch) {
    const CHUNK = 256 << 10, total = h.prefetch;
    let loaded = 0, left = 0;
    progress(0, total, false);
    Promise.resolve(disk.read(0, [new Uint8Array(total)])).catch(() => {});
    for (let at = 0; at < total; at += CHUNK) {
      left++;
      const size = Math.min(CHUNK, total - at);
      Promise.resolve(disk.read(at, [new Uint8Array(1)])).catch(() => {}).then(() => {
        loaded += size;
        progress(loaded, total, --left === 0);
      });
    }
  } else progress(0, 0, true);
  warm = h?.background ? warmSet(disk, h.prefetch, h.background) : null;
  return disk;
}

// The distro header: "KWDISTRO", u32 version 1, u32 length, u64 size, u64 prefetch, the
// distro's name and image id, and from length 136 a u64 background at 128 (little-endian).
function distroHeader(b, size) {
  if (b.length < 128 || new TextDecoder().decode(b.subarray(0, 8)) !== 'KWDISTRO') return null;
  const v = new DataView(b.buffer, b.byteOffset, b.length);
  const length = v.getUint32(12, true);
  if (v.getUint32(8, true) !== 1 || length < 128 || Number(v.getBigUint64(16, true)) !== size) return null;
  const prefetch = Math.min(Number(v.getBigUint64(24, true)), size);
  const background = length >= 136 && b.length >= 136 ? Math.min(Number(v.getBigUint64(128, true)), size) : 0;
  return { prefetch, background: background > prefetch ? background : 0 };
}

// The warm set's download, under the machine: a bar, Pause and Resume, and Cancel. It reads the
// image through the disk in pieces, so a pause or a cancel takes effect at the next piece; what
// it has fetched stays. With the browser's data saver on, it waits for Resume.
function warmSet(disk, from, to) {
  const PIECE = 4 << 20;
  const box = document.getElementById('pg-warm');
  const msg = box?.querySelector('.pg-warm-msg');
  const progress = box?.querySelector('.pg-warm-bar');
  const pauseBtn = box?.querySelector('[data-act="pause"]');
  const cancelBtn = box?.querySelector('[data-act="cancel"]');
  const mb = (n) => (n / 1048576).toFixed(0);
  let at = from, state = 'idle', running = false, error = '';
  const render = () => {
    if (!box) return;
    if (state === 'cancelled') { box.hidden = true; return; }
    const total = to - from, done = at - from;
    box.dataset.state = state;
    progress.value = total ? done / total : 1;
    pauseBtn.hidden = cancelBtn.hidden = state === 'done' || state === 'failed';
    pauseBtn.textContent = state === 'paused' ? (done ? 'Resume' : 'Start') : 'Pause';
    msg.textContent =
      state === 'done' ? `Editors and compilers ready (${mb(total)} MB)`
      : state === 'failed' ? `Preloading stopped (${error}); programs load as they start`
      : state === 'paused' && !done ? `Preload the editors and compilers (${mb(total)} MB)`
      : `${state === 'paused' ? 'Paused' : 'Preloading the editors and compilers'}: ${mb(done)} of ${mb(total)} MB`;
    box.title = 'vim, emacs, ycxx, g++, tmux and mc start at once once this is done';
    box.hidden = false;
  };
  const run = async () => {
    if (running) return;
    running = true;
    const buf = new Uint8Array(PIECE);
    try {
      while (state === 'running' && at < to) {
        const n = Math.min(PIECE, to - at);
        await disk.read(at, [n === PIECE ? buf : buf.subarray(0, n)]);
        at += n;
        render();
      }
      if (at >= to) {
        state = 'done';
        render();
        setTimeout(() => { if (box) box.hidden = true; }, 6000);
      }
    } catch (err) {
      state = 'failed';
      error = String(err && err.message || err).slice(0, 80);
      render();
    } finally {
      running = false;
    }
  };
  pauseBtn?.addEventListener('click', () => {
    state = state === 'paused' ? 'running' : 'paused';
    render();
    if (state === 'running') run();
  });
  cancelBtn?.addEventListener('click', () => {
    state = 'cancelled';
    render();
  });
  return {
    start() {
      if (state !== 'idle') return;
      state = navigator.connection?.saveData ? 'paused' : 'running';
      render();
      run();
    },
  };
}

// The start-up's stages under the machine, e.g. "Started in 2.1s: kernel download 1.4s,
// preparing 0.3s, machine set-up 0.1s, Linux boot to a shell 0.3s".
function timing(m) {
  const el = document.getElementById('pg-timing');
  if (!el) return;
  const s = (a, b) => `${((b - a) / 1000).toFixed(1)}s`;
  const parts = [];
  if (m.downloaded) parts.push(`kernel download ${s(m.start, m.downloaded)}`);
  if (m.downloaded && m.compiled) parts.push(`preparing ${s(m.downloaded, m.compiled)}`);
  if (m.compiled && m.booting) parts.push(`machine set-up ${s(m.compiled, m.booting)}`);
  if (m.booting && m.shell) parts.push(`Linux boot to a shell ${s(m.booting, m.shell)}`);
  const end = m.shell || m.ready;
  el.textContent = `Started in ${s(m.start, end)}${parts.length ? `: ${parts.join(', ')}` : ''}.`;
  el.hidden = false;
}

boot().catch((err) => {
  vmReady.reject(err);
  if (String(err && err.message) !== 'unsupported') say(`<strong>The machine did not start.</strong> ${String(err && err.message || err)}`, 'error');
});
wm.start(1);

// The steps as tabs: one group at a time. A link to #steps-<group> opens its tab, the arrow keys
// move between tabs, and the last tab is remembered. Without this script every group shows.
(function stepTabs() {
  const section = document.getElementById('steps');
  const tabs = [...(section?.querySelectorAll('.step-nav [role="tab"]') || [])];
  if (!tabs.length) return;
  const panel = (tab) => document.getElementById(tab.getAttribute('aria-controls'));
  const select = (tab, { focus = false, remember = true } = {}) => {
    for (const t of tabs) {
      const on = t === tab;
      t.setAttribute('aria-selected', String(on));
      t.tabIndex = on ? 0 : -1;
      panel(t).hidden = !on;
    }
    if (focus) tab.focus();
    // Bring the tab into the strip's view; scrollIntoView would scroll the page as well.
    const strip = tab.parentElement, x = tab.offsetLeft - strip.offsetLeft;
    if (x < strip.scrollLeft || x + tab.offsetWidth > strip.scrollLeft + strip.clientWidth) strip.scrollLeft = Math.max(0, x - 8);
    if (remember) try { localStorage.setItem('ycxx-playground-steps', tab.id); } catch { /* optional */ }
  };
  const fromHash = () => tabs.find((t) => `#${t.getAttribute('aria-controls')}` === location.hash);
  let saved = null;
  try { saved = document.getElementById(localStorage.getItem('ycxx-playground-steps') || ''); } catch { /* optional */ }
  section.classList.add('steps-tabbed');
  // On phones the site's bar stays at the top; the tabs stick under it.
  const bar = document.querySelector('.mobile-bar');
  const sticky = () => document.documentElement.style.setProperty('--sticky-top', `${bar && bar.offsetHeight ? bar.offsetHeight : 0}px`);
  sticky();
  window.addEventListener('resize', sticky);
  select(fromHash() || (tabs.includes(saved) ? saved : tabs[0]), { remember: false });
  for (const t of tabs) {
    t.addEventListener('click', (e) => { e.preventDefault(); select(t); history.replaceState(null, '', t.getAttribute('href')); });
    t.addEventListener('keydown', (e) => {
      const i = tabs.indexOf(t), step = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
      if (!step) return;
      e.preventDefault();
      const next = tabs[(i + step + tabs.length) % tabs.length];
      select(next, { focus: true });
      history.replaceState(null, '', next.getAttribute('href'));
    });
  }
  window.addEventListener('hashchange', () => { const t = fromHash(); if (t) { select(t); section.scrollIntoView({ block: 'start' }); } });
})();

// Docked steps on wide screens: once the machine reaches the top of the window, it stays there,
// widened, and the steps attach on its right with their own scroll (try.css, .pg-docked). A window
// further both scroll away; back above the machine, the page is as before. The zone's top
// does not move between the two layouts, so neither jumps.
(function dock() {
  const zone = document.querySelector('.pg-zone');
  if (!zone) return;
  const wide = matchMedia('(min-width: 1180px)');
  let docked = false;
  const place = () => {
    zone.style.removeProperty('--dock-left');
    zone.style.removeProperty('--dock-width');
    const left = zone.getBoundingClientRect().left, width = document.documentElement.clientWidth;
    zone.style.setProperty('--dock-left', `${-left}px`);
    zone.style.setProperty('--dock-width', `${width}px`);
  };
  const set = (on) => {
    if (on === docked) return;
    docked = on;
    if (on) place();
    zone.classList.toggle('pg-docked', on);
  };
  const update = () => {
    if (!wide.matches || document.fullscreenElement) { set(false); return; }
    const top = zone.getBoundingClientRect().top + scrollY;
    if (!docked && scrollY >= top - 12) set(true);
    else if (docked && scrollY < top - 80) set(false);
  };
  addEventListener('scroll', update, { passive: true });
  addEventListener('resize', () => { if (docked) { zone.classList.remove('pg-docked'); place(); zone.classList.add('pg-docked'); } update(); });
  wide.addEventListener('change', update);
  update();
})();

// The disks earlier versions of the page kept in this browser (IndexedDB databases named kwdisk:…),
// which nothing reads now (#2462).
(async () => {
  try {
    for (const db of (await indexedDB.databases?.()) || []) if (db.name?.startsWith('kwdisk')) indexedDB.deleteDatabase(db.name);
  } catch { /* storage unavailable */ }
})();

// Copy and run buttons beside the guide's commands.
async function runInTerminal(cmd) {
  // On a phone the playground covers the screen to show the result; elsewhere it scrolls into view.
  if (wm.narrow) wm.expand(true);
  else root.scrollIntoView({ behavior: 'smooth', block: 'center' });
  await wm.paste(cmd, { run: true });
}

document.addEventListener('click', async (e) => {
  const b = e.target.closest('[data-copy],[data-run]');
  if (!b) return;
  const text = b.closest('.cmd')?.querySelector('code')?.textContent ?? '';
  if (b.hasAttribute('data-run')) {
    await runInTerminal(text);
  } else {
    try { await navigator.clipboard.writeText(text); } catch { return; }
  }
  b.classList.add('done');
  setTimeout(() => b.classList.remove('done'), 1200);
});

window.playgroundSamples = initSamplesBrowser(document.getElementById('pg-samples-browser'), {
  getVm: () => vm,
  engine: termEngine,
  getBridge: () => window.playgroundBridge,
});
