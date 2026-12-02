// The playground's window manager (ycxx.org/try/, #1990): terminal windows on the page, each an
// xterm.js terminal on its own pty in one guest. Windows move, resize, snap to halves and quarters,
// minimise to the dock, maximise, and tile in four layouts. The backend is a function that spawns a
// pty ({cols, rows} → {output, write, resize, close, ended, pts}); the page gives it unkernel's
// vm.spawn (playground.js), and tests a stand-in.

// The terminal engine is the page's choice (playground.js): Ghostty's emulator compiled to
// WebAssembly (ghostty-web), or xterm.js. Both offer xterm.js's API; `engine` is {Terminal, FitAddon,
// handlerBlocks, wantsText, wholeCells, keepClosedMemory, themeAtCreation}: whether a custom key
// handler's true means "block this key", whether the terminal should be written text rather than
// bytes, whether its cells are whole pixels, whether a closed terminal's memory must stay allocated
// (see close()), and whether its colours are fixed when it is created (see retheme()).

export const MODES = [
  { id: 'float', name: 'Floating', key: 'f' },
  { id: 'main', name: 'Main and stack', key: 't' },
  { id: 'columns', name: 'Columns', key: 'c' },
  { id: 'rows', name: 'Rows', key: 'r' },
  { id: 'grid', name: 'Grid', key: 'g' },
];
const GAP = 8, MIN_W = 300, MIN_H = 150, EDGE = 28, NARROW = 720, DETACH = 110;
const ICON = {
  min: '<svg viewBox="0 0 12 12"><path d="M2.5 9h7"/></svg>',
  max: '<svg viewBox="0 0 12 12"><rect x="2.5" y="2.5" width="7" height="7" rx="1"/></svg>',
  restore: '<svg viewBox="0 0 12 12"><rect x="2" y="4" width="6" height="6" rx="1"/><path d="M4 4V2.6c0-.3.3-.6.6-.6H9.4c.3 0 .6.3.6.6v4.8c0 .3-.3.6-.6.6H8"/></svg>',
  close: '<svg viewBox="0 0 12 12"><path d="m3 3 6 6M9 3 3 9"/></svg>',
  term: '<svg viewBox="0 0 16 16"><rect x="1.5" y="2.5" width="13" height="11" rx="2"/><path d="m4.5 6 2 2-2 2M8.5 10.5h3"/></svg>',
  float: '<svg viewBox="0 0 20 16"><rect x="1.5" y="1.5" width="11" height="8" rx="1.5"/><rect x="7.5" y="6.5" width="11" height="8" rx="1.5"/></svg>',
  main: '<svg viewBox="0 0 20 16"><rect x="1.5" y="1.5" width="10" height="13" rx="1.5"/><rect x="13.5" y="1.5" width="5" height="5.5" rx="1.2"/><rect x="13.5" y="9" width="5" height="5.5" rx="1.2"/></svg>',
  columns: '<svg viewBox="0 0 20 16"><rect x="1.5" y="1.5" width="4.6" height="13" rx="1.2"/><rect x="7.7" y="1.5" width="4.6" height="13" rx="1.2"/><rect x="13.9" y="1.5" width="4.6" height="13" rx="1.2"/></svg>',
  rows: '<svg viewBox="0 0 20 16"><rect x="1.5" y="1.5" width="17" height="3.6" rx="1.2"/><rect x="1.5" y="6.2" width="17" height="3.6" rx="1.2"/><rect x="1.5" y="10.9" width="17" height="3.6" rx="1.2"/></svg>',
  grid: '<svg viewBox="0 0 20 16"><rect x="1.5" y="1.5" width="7.8" height="5.8" rx="1.2"/><rect x="10.7" y="1.5" width="7.8" height="5.8" rx="1.2"/><rect x="1.5" y="8.7" width="7.8" height="5.8" rx="1.2"/><rect x="10.7" y="8.7" width="7.8" height="5.8" rx="1.2"/></svg>',
  plus: '<svg viewBox="0 0 16 16"><path d="M8 3v10M3 8h10"/></svg>',
  smaller: '<svg viewBox="0 0 16 16"><path d="M3.5 8h9"/></svg>',
  larger: '<svg viewBox="0 0 16 16"><path d="M8 3.5v9M3.5 8h9"/></svg>',
  full: '<svg viewBox="0 0 16 16"><path d="M2.5 6V2.5H6M10 2.5h3.5V6M13.5 10v3.5H10M6 13.5H2.5V10"/></svg>',
  help: '<svg viewBox="0 0 16 16"><circle cx="8" cy="8" r="6"/><path d="M6.3 6.3a1.8 1.8 0 1 1 2.4 1.7c-.5.2-.7.6-.7 1.1v.3M8 11.4v.1"/></svg>',
};

const PREFIX = { key: ' ', ctrlKey: true, shiftKey: true, label: 'Ctrl Shift Space' };
const SHORTCUTS = [
  ['Enter or n', 'new terminal'], ['x', 'close the focused terminal'], ['m', 'maximise or restore'],
  ['z', 'minimise'], ['Tab', 'next terminal'], ['1 … 9', 'terminal by number'],
  ['← → ↑ ↓', 'focus the neighbour'], ['Shift ← → ↑ ↓', 'snap to that half (floating)'],
  ['f t c r g', 'floating, main and stack, columns, rows, grid'], ['[ ]', 'narrower or wider main'],
  ['- + 0', 'smaller, larger, default text'], ['?', 'this list'],
];

function el(tag, cls, html) {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (html != null) e.innerHTML = html;
  return e;
}

function button(cls, icon, label) {
  const b = el('button', cls, ICON[icon]);
  b.type = 'button';
  b.title = label;
  b.setAttribute('aria-label', label);
  return b;
}

const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

// The xterm.js theme from the page's CSS custom properties (try.css: --t-*), light or dark.
function theme(root) {
  const cs = getComputedStyle(root);
  const v = (n) => cs.getPropertyValue(`--t-${n}`).trim();
  const names = ['black', 'red', 'green', 'yellow', 'blue', 'magenta', 'cyan', 'white'];
  const t = { background: v('bg'), foreground: v('fg'), cursor: v('cursor'), cursorAccent: v('bg'),
              selectionBackground: v('selection'), scrollbarSliderBackground: v('scroll'),
              scrollbarSliderHoverBackground: v('scroll-hover'), scrollbarSliderActiveBackground: v('scroll-hover') };
  for (const n of names) {
    t[n] = v(n);
    t['bright' + n[0].toUpperCase() + n.slice(1)] = v('bright-' + n);
  }
  return t;
}

function describeEnd(end) {
  if (!end) return 'the session ended';
  if (end.type === 'exit') return `exited with status ${end.code}`;
  if (end.type === 'signal') return `killed by signal ${end.signal}`;
  if (end.type === 'closed') return 'closed';
  return 'the connection was lost';
}

export class WindowManager {
  // `root`: an empty element the playground fills. `spawn({cols, rows})`: a pty. `storageKey`: where
  // the layout is remembered (localStorage, best effort).
  constructor(root, { spawn, engine, storageKey = 'ycxx-playground-layout', fontSize = 13 } = {}) {
    this.engine = engine;
    this.root = root;
    this.spawn = spawn;
    this.storageKey = storageKey;
    this.windows = [];        // in tiling order
    this.mode = 'main';
    this.ratio = 0.6;         // the main window's share in 'main'
    this.fontSize = fontSize;
    this.defaultFontSize = fontSize;
    this.z = 10;
    this.counter = 0;
    this.focused = null;
    this.armed = false;
    this.build();
    this.load();
  }

  // ------------------------------------------------------------------ structure

  build() {
    const r = this.root;
    r.classList.add('pg');
    r.tabIndex = -1;
    this.desk = el('div', 'pg-desk');
    this.ghost = el('div', 'pg-ghost');
    this.empty = el('div', 'pg-empty', `<p>No terminals open.</p>`);
    const again = button('pg-btn pg-empty-new', 'plus', 'New terminal');
    again.insertAdjacentHTML('beforeend', '<span>New terminal</span>');
    again.addEventListener('click', () => this.open());
    this.empty.append(again);
    this.desk.append(this.ghost, this.empty);

    this.dock = el('div', 'pg-dock');
    this.tasks = el('div', 'pg-tasks');
    this.tasks.setAttribute('role', 'tablist');
    this.tasks.setAttribute('aria-label', 'Terminals');
    const add = button('pg-btn pg-new', 'plus', 'New terminal (Ctrl Shift Space, then Enter)');
    add.addEventListener('click', () => this.open());
    const modes = el('div', 'pg-modes');
    modes.setAttribute('role', 'radiogroup');
    modes.setAttribute('aria-label', 'Layout');
    this.modeButtons = {};
    for (const m of MODES) {
      const b = button('pg-btn pg-mode', m.id, `${m.name} (Ctrl Shift Space, then ${m.key})`);
      b.setAttribute('role', 'radio');
      b.addEventListener('click', () => this.setMode(m.id));
      this.modeButtons[m.id] = b;
      modes.append(b);
    }
    const text = el('div', 'pg-text');
    const smaller = button('pg-btn', 'smaller', 'Smaller text');
    const larger = button('pg-btn', 'larger', 'Larger text');
    smaller.addEventListener('click', () => this.setFont(this.fontSize - 1));
    larger.addEventListener('click', () => this.setFont(this.fontSize + 1));
    this.fontLabel = el('span', 'pg-font');
    text.append(smaller, this.fontLabel, larger);
    const help = button('pg-btn', 'help', 'Keyboard shortcuts');
    help.addEventListener('click', () => this.toggleHelp());
    const full = button('pg-btn', 'full', 'Full screen');
    full.addEventListener('click', () => this.toggleFullscreen());
    const tools = el('div', 'pg-tools');
    tools.append(modes, text, help, full);
    this.dock.append(add, this.tasks, tools);

    this.help = el('div', 'pg-help');
    this.help.setAttribute('role', 'dialog');
    this.help.setAttribute('aria-label', 'Keyboard shortcuts');
    this.help.innerHTML = `<div class="pg-help-card"><h3>Keyboard</h3>
      <p>Press <kbd>Ctrl</kbd> <kbd>Shift</kbd> <kbd>Space</kbd>, then:</p>
      <dl>${SHORTCUTS.map(([k, d]) => `<dt>${k.split(' ').map(x => x === 'or' || x === '…' ? x : `<kbd>${x}</kbd>`).join(' ')}</dt><dd>${d}</dd>`).join('')}</dl>
      <p class="pg-help-more">With the mouse: drag a title bar to move a terminal, to an edge to snap it, to the top to maximise it;
      drag an edge or a corner to resize; double-click a title bar to maximise. Floating, keep pushing past the playground's edge to pull a terminal out onto the page; drag it back over the playground to put it back. In a tiled layout, drop a terminal on another to swap them.</p></div>`;
    this.help.addEventListener('click', (e) => { if (e.target === this.help) this.toggleHelp(false); });
    this.hint = el('div', 'pg-hint', `<kbd>Ctrl</kbd> <kbd>Shift</kbd> <kbd>Space</kbd> … press a key, <kbd>?</kbd> for the list`);

    // Keys a phone's keyboard lacks: shown on touch screens and in the narrow layout. Ctrl and Alt
    // stay down for the next key typed. A key never takes focus, so the keyboard stays up.
    this.keys = el('div', 'pg-keys');
    this.keys.setAttribute('role', 'toolbar');
    this.keys.setAttribute('aria-label', 'Extra keys');
    this.mods = { ctrl: false, alt: false };
    const KEYS = [
      ['Esc', 'esc'], ['Tab', 'tab'], ['Ctrl', 'ctrl'], ['Alt', 'alt'],
      ['←', 'left'], ['↓', 'down'], ['↑', 'up'], ['→', 'right'],
      ['|', '|'], ['~', '~'], ['/', '/'], ['-', '-'], [':', ':'], ['*', '*'], ['&', '&'],
      ['Home', 'home'], ['End', 'end'], ['PgUp', 'pgup'], ['PgDn', 'pgdn'], ['Paste', 'paste'],
    ];
    for (const [label, k] of KEYS) {
      const b = el('button', `pg-key${k === 'ctrl' || k === 'alt' ? ' pg-mod' : ''}`);
      b.type = 'button';
      b.textContent = label;
      b.dataset.k = k;
      b.tabIndex = -1;
      b.addEventListener('pointerdown', (e) => e.preventDefault());
      b.addEventListener('click', (e) => { e.preventDefault(); this.extraKey(k); });
      this.keys.append(b);
    }

    r.append(this.desk, this.keys, this.dock, this.help, this.hint);
    if (window.visualViewport) {
      const vv = () => {
        r.style.setProperty('--vv-top', `${visualViewport.offsetTop}px`);
        r.style.setProperty('--vv-h', `${visualViewport.height}px`);
      };
      visualViewport.addEventListener('resize', vv);
      visualViewport.addEventListener('scroll', vv);
      vv();
    }

    // Windows pulled out of the playground live in a layer over the whole page.
    this.layer = el('div', 'pg-layer');
    document.body.append(this.layer);
    addEventListener('resize', () => this.layout(false));
    this.deskObserver = new ResizeObserver(() => this.layout(false));
    this.deskObserver.observe(this.desk);
    r.addEventListener('keydown', (e) => this.key(e), true);
    // The theme picked or the system's changed (theme.js): the terminals take its palette.
    addEventListener('themechange', () => this.retheme());
    new MutationObserver(() => this.retheme()).observe(document.documentElement, { attributes: true, attributeFilter: ['data-theme'] });
    document.addEventListener('fullscreenchange', () => this.root.classList.toggle('pg-fullscreen', document.fullscreenElement === this.root));
  }

  // ------------------------------------------------------------------ windows

  // A new terminal window with a fresh shell. `geom` and `state` restore a saved window.
  async open({ geom, state = 'normal', snapped = null, focus = true, detached = false, vgeom = null } = {}) {
    const n = ++this.counter;
    const w = { n, title: `Terminal ${n}`, state, snapped, geom: geom || this.cascade(), pty: null, ended: false };
    w.el = el('div', 'pg-win');
    w.el.setAttribute('role', 'group');
    w.el.setAttribute('aria-label', w.title);
    w.bar = el('header', 'pg-bar');
    w.dot = el('span', 'pg-dot');
    w.titleEl = el('span', 'pg-title', '');
    w.titleEl.textContent = w.title;
    w.info = el('span', 'pg-info');
    const buttons = el('span', 'pg-buttons');
    w.minB = button('pg-wb pg-min', 'min', 'Minimise');
    w.maxB = button('pg-wb pg-max', 'max', 'Maximise');
    w.closeB = button('pg-wb pg-close', 'close', 'Close');
    buttons.append(w.minB, w.maxB, w.closeB);
    w.bar.append(el('span', 'pg-icon', ICON.term), w.dot, w.titleEl, w.info, buttons);
    w.body = el('div', 'pg-body');
    w.size = el('div', 'pg-size');
    w.el.append(w.bar, w.body, w.size);
    for (const d of ['n', 's', 'e', 'w', 'ne', 'nw', 'se', 'sw']) {
      const h = el('div', `pg-rz pg-rz-${d}`);
      h.dataset.dir = d;
      h.addEventListener('pointerdown', (e) => this.startResize(e, w, d));
      w.el.append(h);
    }
    w.minB.addEventListener('click', (e) => { e.stopPropagation(); this.minimise(w); });
    w.maxB.addEventListener('click', (e) => { e.stopPropagation(); this.toggleMax(w); });
    w.closeB.addEventListener('click', (e) => { e.stopPropagation(); this.close(w); });
    w.bar.addEventListener('pointerdown', (e) => this.startMove(e, w));
    w.bar.addEventListener('dblclick', (e) => { if (!e.target.closest('button')) this.toggleMax(w); });
    w.el.addEventListener('pointerdown', () => this.focus(w), true);

    w.task = el('button', 'pg-task');
    w.task.type = 'button';
    w.task.setAttribute('role', 'tab');
    w.task.innerHTML = `<span class="pg-task-n">${n}</span><span class="pg-task-t"></span>`;
    w.task.querySelector('.pg-task-t').textContent = w.title;
    w.task.addEventListener('click', () => this.taskClick(w));
    this.tasks.append(w.task);

    this.windows.push(w);
    if (detached && vgeom && !this.narrow) { w.detached = true; w.vgeom = { ...vgeom }; this.layer.append(w.el); }
    else { w.detached = false; this.desk.append(w.el); }
    const fontFamily = getComputedStyle(this.root).getPropertyValue('--t-font').trim() || 'monospace';
    w.term = new this.engine.Terminal({
      fontFamily, fontSize: this.cellFontSize(fontFamily), lineHeight: 1.15, cursorBlink: true, cursorStyle: 'block', allowProposedApi: false,
      scrollback: 5000, theme: theme(this.root), macOptionIsMeta: true, rightClickSelectsWord: true,
    });
    w.fit = new this.engine.FitAddon();
    w.term.loadAddon(w.fit);
    w.term.open(w.body);
    w.term.onTitleChange((t) => this.retitle(w, t));
    w.term.onData((d) => this.input(w, d));
    w.term.onBinary?.((d) => w.pty && !w.ended && w.pty.write(Uint8Array.from(d, (c) => c.charCodeAt(0))));
    w.term.onResize(({ cols, rows }) => {
      if (w.pty && !w.ended) w.pty.resize(cols, rows);
      this.showSize(w);
    });
    // xterm.js processes a key when the handler returns true; ghostty-web blocks it then.
    w.term.attachCustomKeyEventHandler((e) => {
      const process = this.termKey(w, e);
      return this.engine.handlerBlocks ? !process : process;
    });
    let pending = 0;
    w.observer = new ResizeObserver(() => {
      cancelAnimationFrame(pending);
      pending = requestAnimationFrame(() => this.fit(w));
    });
    w.observer.observe(w.body);
    this.layout(true);
    if (focus) this.focus(w);
    this.save();
    await this.connect(w);
    return w;
  }

  fit(w) {
    if (w.state === 'min' || !w.body.clientWidth) return;
    try { w.fit.fit(); } catch { /* not laid out yet */ }
  }

  async connect(w) {
    w.ended = false;
    w.el.classList.remove('pg-ended');
    w.el.classList.add('pg-starting');
    this.fit(w);
    try {
      w.pty = await this.spawn({ cols: w.term.cols, rows: w.term.rows });
    } catch (err) {
      w.el.classList.remove('pg-starting');
      w.ended = true;
      w.el.classList.add('pg-ended');
      w.term.write(`\r\n\x1b[31mCould not start a shell: ${String(err && err.message || err)}\x1b[0m\r\n`);
      return;
    }
    w.el.classList.remove('pg-starting');
    if (!this.windows.includes(w)) { w.pty.close(); return; }
    w.info.textContent = w.pty.pts != null ? `pts/${w.pty.pts}` : '';
    if (w.pty.cols !== w.term.cols || w.pty.rows !== w.term.rows) w.pty.resize(w.term.cols, w.term.rows);
    const pty = w.pty;
    const reader = pty.output.getReader();
    const text = this.engine.wantsText ? new TextDecoder() : null;
    (async () => {
      try {
        for (;;) {
          const { value, done } = await reader.read();
          if (done) break;
          // ghostty-web sees title sequences (OSC 0 and 2) only in text, so it gets the bytes decoded.
          const chunk = text ? text.decode(value, { stream: true }) : value;
          // Read on only once the terminal has taken the chunk in: the guest program waits meanwhile.
          await new Promise((resolve) => w.term.write(chunk, resolve));
        }
      } catch { /* the session failed; `ended` says how */ }
    })();
    let end;
    try { end = await pty.ended; } catch (err) { end = { type: 'error', message: String(err && err.message || err) }; }
    if (w.pty !== pty || !this.windows.includes(w)) return;
    w.ended = true;
    w.el.classList.add('pg-ended');
    const why = end.type === 'error' ? end.message : describeEnd(end);
    w.term.write(`\r\n\x1b[2m── ${why}. Press Enter for a new shell. ──\x1b[0m\r\n`);
    this.retitle(w, w.title);
  }

  input(w, data) {
    if (w.ended) {
      if (data === '\r') { w.term.reset(); this.connect(w); }
      return;
    }
    if ((this.mods.ctrl || this.mods.alt) && data.length === 1) {
      // A key typed while the extra keys' Ctrl or Alt is down: Ctrl makes a control character,
      // Alt sends Escape first, as xterm.js does for a hardware Alt.
      let d = data;
      if (this.mods.ctrl) {
        const c = d.toLowerCase().charCodeAt(0);
        if (c >= 97 && c <= 122) d = String.fromCharCode(c - 96);
        else if ('@[\\]^_'.includes(d)) d = String.fromCharCode(d.charCodeAt(0) - 64);
        else if (d === ' ') d = '\0';
        else if (d === '?') d = '\x7f';
      }
      if (this.mods.alt) d = '\x1b' + d;
      data = d;
      this.setMod('ctrl', false);
      this.setMod('alt', false);
    }
    w.pty && w.pty.write(data);
  }

  setMod(mod, on) {
    this.mods[mod] = on;
    this.keys.querySelector(`[data-k="${mod}"]`)?.classList.toggle('pg-on', on);
  }

  extraKey(k) {
    const w = this.focused;
    if (!w) return;
    if (k === 'ctrl' || k === 'alt') { this.setMod(k, !this.mods[k]); w.term.focus(); return; }
    if (k === 'paste') {
      navigator.clipboard?.readText().then((t) => t && w.term.paste(t)).catch(() => {});
      w.term.focus();
      return;
    }
    // Cursor keys follow the terminal's mode: vim and less switch to application cursor keys.
    // DECCKM (mode 1): xterm.js reports it in `modes`, ghostty-web through getMode().
    const app = w.term.modes ? w.term.modes.applicationCursorKeysMode : !!w.term.getMode?.(1);
    const csi = (c) => (app ? '\x1bO' : '\x1b[') + c;
    const seq = {
      esc: '\x1b', tab: '\t', left: csi('D'), right: csi('C'), up: csi('A'), down: csi('B'),
      home: csi('H'), end: csi('F'), pgup: '\x1b[5~', pgdn: '\x1b[6~',
    }[k] ?? k;
    if (seq.length === 1 && seq !== '\x1b' && seq !== '\t') this.input(w, seq);
    else {
      const mod = this.mods.alt && !seq.startsWith('\x1b') ? '\x1b' : '';
      if (!w.ended && w.pty) w.pty.write(mod + seq);
      this.setMod('ctrl', false);
      this.setMod('alt', false);
    }
    w.term.focus();
  }

  // Type `text` into the focused terminal (a new one if none), as if pasted; `run` adds Enter.
  async paste(text, { run = false } = {}) {
    let w = this.focused && this.windows.includes(this.focused) ? this.focused : null;
    if (!w) w = await this.open();
    if (w.state === 'min') this.restore(w);
    this.focus(w);
    while (!w.pty && !w.ended) await new Promise((r) => setTimeout(r, 50));
    if (w.ended) return;
    w.term.paste(text);
    if (run) w.pty.write('\r');
  }

  retitle(w, t) {
    w.title = t || `Terminal ${w.n}`;
    w.titleEl.textContent = w.title;
    w.titleEl.title = w.title;
    w.task.querySelector('.pg-task-t').textContent = w.title;
    w.el.setAttribute('aria-label', w.title);
    w.task.classList.toggle('pg-task-ended', w.ended);
  }

  close(w) {
    const i = this.windows.indexOf(w);
    if (i < 0) return;
    this.windows.splice(i, 1);
    w.observer.disconnect();
    if (w.pty && !w.ended) w.pty.close().catch(() => {});
    // ghostty-web 0.4.0 gives the memory a closed terminal frees to the next one without clearing
    // it: a terminal opened after another closed showed stray characters at the ends of its rows.
    // A closed terminal's WebAssembly side (its screen and scrollback) stays allocated instead.
    if (this.engine.keepClosedMemory && w.term.wasmTerm) w.term.wasmTerm.free = () => {};
    w.term.dispose();
    w.el.remove();
    w.task.remove();
    if (this.focused === w) {
      this.focused = null;
      const next = this.visible().sort((a, b) => b.z - a.z)[0];
      if (next) this.focus(next);
    }
    this.layout(true);
    this.save();
  }

  // Focus `w`: on top, highlighted, its tab selected; `keyboard` also gives it the keyboard (not on
  // page load, which would scroll the page to the playground and raise a phone's keyboard).
  focus(w, keyboard = true) {
    if (!w) return;
    if (this.focused !== w) {
      for (const o of this.windows) {
        o.el.classList.toggle('pg-focused', o === w);
        o.task.classList.toggle('pg-task-on', o === w);
        o.task.setAttribute('aria-selected', String(o === w));
      }
      this.focused = w;
      if (this.narrow) this.layout(false);
    }
    w.z = ++this.z;
    w.el.style.zIndex = w.z;
    if (keyboard && (!w.term.textarea || document.activeElement !== w.term.textarea)) w.term.focus();
  }

  minimise(w) {
    w.state = 'min';
    w.el.classList.add('pg-minimised');
    w.task.classList.add('pg-task-min');
    if (this.focused === w) {
      this.focused = null;
      w.el.classList.remove('pg-focused');
      w.task.classList.remove('pg-task-on');
      const next = this.visible().sort((a, b) => b.z - a.z)[0];
      if (next) this.focus(next);
    }
    this.layout(true);
    this.save();
  }

  restore(w) {
    if (w.state === 'min') {
      w.state = w.wasMax ? 'max' : 'normal';
      w.el.classList.remove('pg-minimised');
      w.task.classList.remove('pg-task-min');
    }
    this.layout(true);
    this.save();
  }

  toggleMax(w) {
    if (w.detached) this.redock(w);
    if (w.state === 'min') { this.restore(w); return; }
    if (w.state === 'max') w.state = 'normal';
    else if (w.snapped && this.mode === 'float') w.snapped = null;
    else w.state = 'max';
    w.wasMax = w.state === 'max';
    this.focus(w);
    this.layout(true);
    this.save();
  }

  taskClick(w) {
    if (w.state === 'min') { this.restore(w); this.focus(w); }
    else if (this.focused === w && !this.narrow) this.minimise(w);
    else this.focus(w);
  }

  visible() { return this.windows.filter((w) => w.state !== 'min'); }

  // ------------------------------------------------------------------ layout

  get narrow() { return this.desk.clientWidth > 0 && this.desk.clientWidth < NARROW; }

  setMode(mode) {
    this.mode = mode;
    for (const w of this.windows) if (w.state === 'max') w.state = 'normal';
    this.layout(true);
    this.save();
  }

  setFont(size) {
    this.fontSize = clamp(size, 9, 24);
    for (const w of this.windows) w.term.options.fontSize = this.cellFontSize(w.term.options.fontFamily);
    this.fontLabel.textContent = `${this.fontSize}px`;
    for (const w of this.windows) this.fit(w);
    this.save();
  }

  retheme() {
    const t = theme(this.root);
    for (const w of this.windows) {
      if (!this.engine.themeAtCreation) { w.term.options.theme = t; continue; }
      // ghostty-web 0.4.0 takes a terminal's colours only when it creates its emulator (a later
      // theme option is ignored, and OSC 4/10/11 change nothing either). The emulator is made again
      // with the new colours, without freeing the old one (see close()), and keeps the screen's text;
      // a size change makes full-screen programs (vim, mc) draw themselves again in the new colours.
      const buf = w.term.buffer.active, lines = [];
      for (let i = 0; i < buf.length; i++) lines.push(buf.getLine(i)?.translateToString(true) ?? '');
      while (lines.length && !lines.at(-1)) lines.pop();
      if (w.term.wasmTerm) w.term.wasmTerm.free = () => {};
      w.term.options.theme = t;
      w.term.reset();
      w.term.renderer?.setTheme?.(t);
      w.term.write(lines.join('\r\n'));
      if (w.pty && !w.ended) {
        const { cols, rows } = w.term;
        w.pty.resize(cols, Math.max(2, rows - 1));
        setTimeout(() => { if (!w.ended) w.pty.resize(w.term.cols, w.term.rows); }, 60);
      }
    }
  }


  deskRect() { return { x: 0, y: 0, w: this.desk.clientWidth, h: this.desk.clientHeight }; }

  // Where a new floating window goes: offset from the last one, inside the desk.
  cascade() {
    const d = this.deskRect();
    const w = clamp(Math.round(d.w * 0.62), MIN_W, Math.max(MIN_W, d.w - 2 * GAP));
    const h = clamp(Math.round(d.h * 0.66), MIN_H, Math.max(MIN_H, d.h - 2 * GAP));
    const k = this.windows.length % 6;
    return { x: clamp(GAP + 28 + k * 32, 0, Math.max(0, d.w - w)), y: clamp(GAP + 20 + k * 28, 0, Math.max(0, d.h - h)), w, h };
  }

  snapRect(where) {
    const d = this.deskRect(), hw = (d.w - 3 * GAP) / 2, hh = (d.h - 3 * GAP) / 2;
    const L = GAP, R = GAP * 2 + hw, T = GAP, B = GAP * 2 + hh;
    return {
      left: { x: L, y: T, w: hw, h: d.h - 2 * GAP }, right: { x: R, y: T, w: hw, h: d.h - 2 * GAP },
      top: { x: L, y: T, w: d.w - 2 * GAP, h: hh }, bottom: { x: L, y: B, w: d.w - 2 * GAP, h: hh },
      nw: { x: L, y: T, w: hw, h: hh }, ne: { x: R, y: T, w: hw, h: hh },
      sw: { x: L, y: B, w: hw, h: hh }, se: { x: R, y: B, w: hw, h: hh },
      max: { x: L, y: T, w: d.w - 2 * GAP, h: d.h - 2 * GAP },
    }[where];
  }

  // The rectangles of the tiled windows `ws`, in order, for `mode`.
  tile(mode, ws) {
    const d = this.deskRect(), n = ws.length, out = [];
    if (!n) return out;
    const W = d.w - 2 * GAP, H = d.h - 2 * GAP;
    if (n === 1) return [{ x: GAP, y: GAP, w: W, h: H }];
    if (mode === 'columns' || mode === 'rows') {
      const across = mode === 'columns', len = ((across ? W : H) - (n - 1) * GAP) / n;
      for (let i = 0; i < n; i++) {
        const o = GAP + i * (len + GAP);
        out.push(across ? { x: o, y: GAP, w: len, h: H } : { x: GAP, y: o, w: W, h: len });
      }
    } else if (mode === 'grid') {
      const cols = Math.ceil(Math.sqrt(n * (d.w / Math.max(1, d.h)) / 1.6)) || 1;
      const c = clamp(cols, 1, n), rows = Math.ceil(n / c);
      const ch = (H - (rows - 1) * GAP) / rows;
      for (let i = 0; i < n; i++) {
        const r = Math.floor(i / c), inRow = r === rows - 1 ? n - r * c : c;
        const cw = (W - (inRow - 1) * GAP) / inRow, k = i - r * c;
        out.push({ x: GAP + k * (cw + GAP), y: GAP + r * (ch + GAP), w: cw, h: ch });
      }
    } else {  // main
      const mw = Math.round((W - GAP) * this.ratio), sw = W - GAP - mw, m = n - 1;
      const sh = (H - (m - 1) * GAP) / m;
      out.push({ x: GAP, y: GAP, w: mw, h: H });
      for (let i = 0; i < m; i++) out.push({ x: GAP * 2 + mw, y: GAP + i * (sh + GAP), w: sw, h: sh });
    }
    return out;
  }

  // Place every window. `animate` slides them (a mode change, a new window); a drag does not.
  layout(animate) {
    const d = this.deskRect();
    if (!d.w || !d.h) return;
    this.root.dataset.mode = this.narrow ? 'tabs' : this.mode;
    for (const m of MODES) {
      const on = m.id === this.mode;
      this.modeButtons[m.id].classList.toggle('pg-on', on);
      this.modeButtons[m.id].setAttribute('aria-checked', String(on));
    }
    this.fontLabel.textContent = `${this.fontSize}px`;
    this.desk.classList.toggle('pg-anim', !!animate);
    this.empty.hidden = this.windows.length > 0;
    const shown = this.visible();
    if (this.narrow) {
      this.redockAll();
      const top = this.focused && shown.includes(this.focused) ? this.focused : shown[shown.length - 1];
      for (const w of this.windows) {
        w.el.classList.toggle('pg-hidden', w !== top);
        if (w === top) this.place(w, { x: 0, y: 0, w: d.w, h: d.h }, 'tab');
      }
      return;
    }
    const tiled = this.mode === 'float' ? [] : shown.filter((w) => w.state !== 'max' && !w.detached);
    const rects = this.tile(this.mode, tiled);
    for (const w of this.windows) {
      w.el.classList.remove('pg-hidden');
      if (w.state === 'min') continue;
      if (w.detached) {
        const v = w.vgeom;
        v.w = clamp(v.w, MIN_W, Math.max(MIN_W, innerWidth));
        v.h = clamp(v.h, MIN_H, Math.max(MIN_H, innerHeight));
        v.x = clamp(v.x, 80 - v.w, innerWidth - 80);
        v.y = clamp(v.y, 0, Math.max(0, innerHeight - 36));
        this.place(w, v, 'detached');
        continue;
      }
      if (w.state === 'max') { this.place(w, this.snapRect('max'), 'max'); continue; }
      const i = tiled.indexOf(w);
      if (i >= 0) { this.place(w, rects[i], 'tiled', i); continue; }
      if (w.snapped) { this.place(w, this.snapRect(w.snapped), 'snapped'); continue; }
      const g = w.geom;
      g.w = clamp(g.w, MIN_W, Math.max(MIN_W, d.w));
      g.h = clamp(g.h, MIN_H, Math.max(MIN_H, d.h));
      g.x = clamp(g.x, 80 - g.w, d.w - 80);
      g.y = clamp(g.y, 0, Math.max(0, d.h - 36));
      this.place(w, g, 'float');
    }
    if (animate) {
      clearTimeout(this.animTimer);
      this.animTimer = setTimeout(() => this.desk.classList.remove('pg-anim'), 260);
    }
  }

  place(w, r, kind, index = -1) {
    const s = w.el.style;
    s.left = `${Math.round(r.x)}px`;
    s.top = `${Math.round(r.y)}px`;
    s.width = `${Math.round(r.w)}px`;
    s.height = `${Math.round(r.h)}px`;
    w.el.dataset.kind = kind;
    w.el.dataset.main = String(kind === 'tiled' && this.mode === 'main' && index === 0);
    w.el.dataset.stack = String(kind === 'tiled' && this.mode === 'main' && index > 0);
    w.rect = { ...r };
    w.maxB.innerHTML = kind === 'max' || kind === 'snapped' ? ICON.restore : ICON.max;
    w.maxB.title = kind === 'max' || kind === 'snapped' ? 'Restore' : 'Maximise';
  }

  showSize(w) {
    w.size.textContent = `${w.term.cols} × ${w.term.rows}`;
    w.size.classList.add('pg-show');
    clearTimeout(w.sizeTimer);
    w.sizeTimer = setTimeout(() => w.size.classList.remove('pg-show'), 700);
  }

  // ------------------------------------------------------------------ pointer

  local(e) {
    const b = this.desk.getBoundingClientRect();
    return { x: e.clientX - b.left, y: e.clientY - b.top };
  }

  // The snap zone at desk point `p` while dragging a floating window, or null.
  zone(p) {
    const d = this.deskRect(), l = p.x < EDGE, r = p.x > d.w - EDGE, t = p.y < EDGE, b = p.y > d.h - EDGE;
    if (t && l) return 'nw';
    if (t && r) return 'ne';
    if (b && l) return 'sw';
    if (b && r) return 'se';
    if (t) return 'max';
    if (l) return 'left';
    if (r) return 'right';
    return null;
  }

  showGhost(r) {
    if (!r) { this.ghost.classList.remove('pg-show'); return; }
    Object.assign(this.ghost.style, { left: `${r.x}px`, top: `${r.y}px`, width: `${r.w}px`, height: `${r.h}px` });
    this.ghost.classList.add('pg-show');
  }

  // Moving a window. In the floating layout the desk's edges and corners snap it to a half, a
  // quarter or the whole desk; pushing on past an edge, by DETACH pixels, pulls it out of the
  // playground onto the page, where it floats over the page until it is dragged back over the
  // playground, which takes it back at once. In a tiled layout, dropping it on another swaps them.
  // Positions are worked out in page (client) coordinates and stored per parent: `geom` in the
  // desk's, `vgeom` in the viewport's.
  startMove(e, w) {
    if (e.button !== 0 || e.target.closest('button') || this.narrow) return;
    e.preventDefault();
    this.focus(w);
    // The snap preview goes under the dragged window and over the others.
    this.ghost.style.zIndex = String(w.z);
    w.z = ++this.z;
    w.el.style.zIndex = String(++this.z);
    const start = { x: e.clientX, y: e.clientY };
    const box = w.el.getBoundingClientRect();
    const grab = { x: start.x - box.left, y: start.y - box.top };   // the pointer within the window
    const floating = this.mode === 'float' || w.state === 'max' || !!w.snapped || w.detached;
    let moved = false, zone = null, target = null;
    const move = (ev) => {
      if (!moved && Math.hypot(ev.clientX - start.x, ev.clientY - start.y) < 5) return;
      const D = this.desk.getBoundingClientRect();
      if (!moved) {
        moved = true;
        this.root.classList.add('pg-dragging');
        this.layer.classList.add('pg-dragging');
        w.el.classList.add('pg-moving');
        if (!w.detached && (w.state === 'max' || w.snapped)) {
          // Leave the maximised or snapped place at the saved size, keeping the pointer at the
          // same fraction of the title bar.
          grab.x = (grab.x / box.width) * w.geom.w;
          w.state = 'normal'; w.snapped = null;
          if (this.mode !== 'float') this.mode = 'float';
          this.layout(false);
        }
      }
      const want = { x: ev.clientX - grab.x, y: ev.clientY - grab.y };
      if (w.detached) {
        const g = w.vgeom;
        g.x = want.x; g.y = Math.max(0, want.y);
        this.place(w, g, 'detached');
        // Back over the playground: it goes back in at once, where it is.
        if (ev.clientX > D.left + 2 && ev.clientX < D.right - 2 && ev.clientY > D.top + 2 && ev.clientY < D.bottom - 2) {
          this.redock(w, { x: want.x - D.left, y: Math.max(0, want.y - D.top), w: g.w, h: g.h });
          this.place(w, w.geom, 'float');
        }
        return;
      }
      const p = { x: ev.clientX - D.left, y: ev.clientY - D.top };
      if (!floating && this.mode !== 'float') {
        this.place(w, { x: want.x - D.left, y: Math.max(0, want.y - D.top), w: w.rect.w, h: w.rect.h }, 'tiled');
        target = this.visible().find((o) => o !== w && !o.detached && p.x >= o.rect.x && p.x <= o.rect.x + o.rect.w && p.y >= o.rect.y && p.y <= o.rect.y + o.rect.h) || null;
        this.showGhost(target ? target.rect : null);
        return;
      }
      // How far the pointer is past the desk's edges: the pressure to pull the window out.
      const over = { x: Math.min(0, ev.clientX - D.left) || Math.max(0, ev.clientX - D.right),
                     y: Math.min(0, ev.clientY - D.top) || Math.max(0, ev.clientY - D.bottom) };
      const pressure = Math.hypot(over.x, over.y);
      if (pressure > DETACH) {
        this.detach(w, { x: want.x, y: Math.max(0, want.y), w: w.geom.w, h: w.geom.h });
        this.strain(w, 0);
        this.showGhost(null);
        zone = null;
        return;
      }
      // Pushing against an edge: the window gives a little (rubber band) and shows the pull.
      const give = 0.22;
      w.geom.x = want.x - D.left - over.x * (1 - give);
      w.geom.y = want.y - D.top - over.y * (1 - give);   // may go above the top while pulled; layout clamps it
      this.place(w, w.geom, 'float');
      this.strain(w, pressure / DETACH);
      zone = this.zone(p);
      this.showGhost(zone ? this.snapRect(zone) : null);
    };
    const up = () => {
      removeEventListener('pointermove', move);
      removeEventListener('pointerup', up);
      removeEventListener('pointercancel', up);
      this.root.classList.remove('pg-dragging');
      this.layer.classList.remove('pg-dragging');
      w.el.classList.remove('pg-moving');
      this.strain(w, 0);
      this.showGhost(null);
      if (!moved) return;
      if (!w.detached && this.mode === 'float') {
        if (zone === 'max') { w.state = 'max'; w.wasMax = true; }
        else if (zone) w.snapped = zone;
      } else if (!w.detached && target) {
        const a = this.windows.indexOf(w), b = this.windows.indexOf(target);
        [this.windows[a], this.windows[b]] = [this.windows[b], this.windows[a]];
        for (const o of this.windows) this.tasks.append(o.task);
      }
      this.layout(true);
      this.save();
    };
    addEventListener('pointermove', move);
    addEventListener('pointerup', up);
    addEventListener('pointercancel', up);
  }

  // How hard a window is being pushed against the desk's edge, 0 to 1 (try.css: --strain).
  strain(w, k) {
    w.el.classList.toggle('pg-straining', k > 0.02);
    w.el.style.setProperty('--strain', Math.min(1, k).toFixed(3));
  }

  // Out of the playground onto the page, at page rectangle `g`.
  detach(w, g) {
    w.detached = true;
    w.state = 'normal'; w.snapped = null;
    w.vgeom = { ...g };
    this.layer.append(w.el);
    this.place(w, w.vgeom, 'detached');
    w.term.focus();
    this.save();
  }

  // Back into the playground, at desk rectangle `g` (by default where it is over the page).
  redock(w, g) {
    if (!w.detached) return;
    if (!g) {
      const D = this.desk.getBoundingClientRect(), v = w.vgeom;
      g = { x: clamp(v.x - D.left, 0, Math.max(0, D.width - v.w)), y: clamp(v.y - D.top, 0, Math.max(0, D.height - v.h)), w: v.w, h: v.h };
    }
    w.detached = false;
    w.geom = { ...g };
    this.desk.append(w.el);
    if (this.focused === w) w.term.focus();
  }

  redockAll() {
    for (const w of this.windows) this.redock(w);
  }

  startResize(e, w, dir) {
    if (e.button !== 0) return;
    e.preventDefault();
    e.stopPropagation();
    this.focus(w);
    const ratioDrag = !w.detached && this.mode === 'main' && w.el.dataset.kind === 'tiled';
    if (!ratioDrag && !w.detached && (w.state === 'max' || w.snapped || w.el.dataset.kind === 'tiled')) {
      // Resizing a placed window floats it at its current place.
      w.geom = { ...w.rect };
      w.state = 'normal'; w.snapped = null;
      if (this.mode !== 'float') this.mode = 'float';
      this.layout(false);
    }
    // A detached window resizes within the viewport, a docked one within the desk.
    const d = w.detached ? { w: innerWidth, h: innerHeight } : this.deskRect();
    const start = { x: e.clientX, y: e.clientY };
    const from = { ...(w.detached ? w.vgeom : w.geom) }, ratio = this.ratio;
    this.root.classList.add('pg-dragging');
    this.layer.classList.add('pg-dragging');
    const move = (ev) => {
      const dx = ev.clientX - start.x, dy = ev.clientY - start.y;
      if (ratioDrag) {
        this.ratio = clamp(ratio + dx / Math.max(1, d.w - 3 * GAP), 0.25, 0.8);
        this.layout(false);
        return;
      }
      const g = { ...from };
      if (dir.includes('e')) g.w = clamp(from.w + dx, MIN_W, d.w - from.x);
      if (dir.includes('s')) g.h = clamp(from.h + dy, MIN_H, d.h - from.y);
      if (dir.includes('w')) { const nw = clamp(from.w - dx, MIN_W, from.x + from.w); g.x = from.x + from.w - nw; g.w = nw; }
      if (dir.includes('n')) { const nh = clamp(from.h - dy, MIN_H, from.y + from.h); g.y = from.y + from.h - nh; g.h = nh; }
      if (w.detached) { w.vgeom = g; this.place(w, g, 'detached'); }
      else { w.geom = g; this.place(w, g, 'float'); }
    };
    const up = () => {
      removeEventListener('pointermove', move);
      removeEventListener('pointerup', up);
      removeEventListener('pointercancel', up);
      this.root.classList.remove('pg-dragging');
      this.layer.classList.remove('pg-dragging');
      this.save();
    };
    addEventListener('pointermove', move);
    addEventListener('pointerup', up);
    addEventListener('pointercancel', up);
  }

  // ------------------------------------------------------------------ keyboard

  isPrefix(e) {
    return e.key === PREFIX.key && e.ctrlKey === PREFIX.ctrlKey && e.shiftKey === PREFIX.shiftKey && !e.altKey && !e.metaKey;
  }

  // xterm.js sees every key the window manager does not take.
  // ghostty-web rounds its cell width up to a whole pixel: 13px Martian Mono (9.1px) would get 10px
  // cells, a tenth wider than the text. It gets the size, a little under this.fontSize, whose glyphs
  // are a whole pixel wide; xterm.js uses fractional cells and keeps this.fontSize.
  cellFontSize(family) {
    if (!this.engine.wholeCells) return this.fontSize;
    const ctx = document.createElement('canvas').getContext('2d');
    ctx.font = `${this.fontSize}px ${family}`;
    const advance = ctx.measureText('M').width;
    return advance > 1 ? Math.floor(advance) * this.fontSize / advance : this.fontSize;
  }

  termKey(w, e) {
    if (e.type !== 'keydown') return true;
    if (this.isPrefix(e) || this.armed) return false;
    // Ctrl Shift C and V copy and paste, as in desktop terminals.
    if (e.ctrlKey && e.shiftKey && (e.key === 'C' || e.key === 'c') && w.term.hasSelection()) {
      navigator.clipboard?.writeText(w.term.getSelection()).catch(() => {});
      return false;
    }
    if (e.ctrlKey && e.shiftKey && (e.key === 'V' || e.key === 'v')) {
      navigator.clipboard?.readText().then((t) => t && w.term.paste(t)).catch(() => {});
      return false;
    }
    return true;
  }

  key(e) {
    if (e.key === 'Escape' && this.help.classList.contains('pg-show')) { this.toggleHelp(false); e.preventDefault(); return; }
    if (this.isPrefix(e)) {
      this.armed = !this.armed;
      this.hint.classList.toggle('pg-show', this.armed);
      e.preventDefault(); e.stopPropagation();
      return;
    }
    if (!this.armed || ['Shift', 'Control', 'Alt', 'Meta'].includes(e.key)) return;
    this.armed = false;
    this.hint.classList.remove('pg-show');
    e.preventDefault(); e.stopPropagation();
    const w = this.focused, k = e.key;
    const arrows = { ArrowLeft: 'left', ArrowRight: 'right', ArrowUp: 'top', ArrowDown: 'bottom' };
    if (k === 'Enter' || k === 'n') this.open();
    else if (k === 'x' && w) this.close(w);
    else if (k === 'm' && w) this.toggleMax(w);
    else if (k === 'z' && w) this.minimise(w);
    else if (k === 'Tab') this.cycle(e.shiftKey ? -1 : 1);
    else if (/^[1-9]$/.test(k)) { const t = this.windows[+k - 1]; if (t) { if (t.state === 'min') this.restore(t); this.focus(t); } }
    else if (arrows[k] && e.shiftKey && w) {
      if (this.mode !== 'float') this.setMode('float');
      w.state = 'normal'; w.snapped = arrows[k] === 'top' ? null : arrows[k];
      if (arrows[k] === 'top') w.state = 'max';
      this.layout(true); this.save();
    }
    else if (arrows[k]) this.neighbour(arrows[k]);
    else if (k === '[' || k === ']') { this.ratio = clamp(this.ratio + (k === ']' ? 0.05 : -0.05), 0.25, 0.8); this.layout(true); this.save(); }
    else if (k === '-' || k === '_') this.setFont(this.fontSize - 1);
    else if (k === '+' || k === '=') this.setFont(this.fontSize + 1);
    else if (k === '0') this.setFont(this.defaultFontSize);
    else if (k === '?' || k === '/') this.toggleHelp();
    else { const m = MODES.find((x) => x.key === k); if (m) this.setMode(m.id); }
    if (this.focused) this.focused.term.focus();
  }

  cycle(step) {
    const ws = this.windows;
    if (!ws.length) return;
    const i = Math.max(0, ws.indexOf(this.focused));
    const t = ws[(i + step + ws.length) % ws.length];
    if (t.state === 'min') this.restore(t);
    this.focus(t);
  }

  // Focus the visible window nearest in `dir` from the focused one's centre.
  neighbour(dir) {
    const w = this.focused;
    if (!w || !w.rect) return;
    const c = (r) => ({ x: r.x + r.w / 2, y: r.y + r.h / 2 }), o = c(w.rect);
    let best = null, bestD = Infinity;
    for (const t of this.visible()) {
      if (t === w || !t.rect) continue;
      const p = c(t.rect), dx = p.x - o.x, dy = p.y - o.y;
      const ok = { left: dx < -1, right: dx > 1, top: dy < -1, bottom: dy > 1 }[dir];
      if (!ok) continue;
      const along = dir === 'left' || dir === 'right' ? Math.abs(dx) : Math.abs(dy);
      const across = dir === 'left' || dir === 'right' ? Math.abs(dy) : Math.abs(dx);
      const dist = along + 2 * across;
      if (dist < bestD) { bestD = dist; best = t; }
    }
    if (best) this.focus(best);
  }

  toggleHelp(show) {
    const on = show ?? !this.help.classList.contains('pg-show');
    this.help.classList.toggle('pg-show', on);
    if (!on && this.focused) this.focused.term.focus();
  }

  // Full screen where the browser allows a page element to be (desktops); elsewhere, and on narrow
  // screens, the playground covers the visible part of the page above the on-screen keyboard.
  toggleFullscreen() {
    this.redockAll();
    if (document.fullscreenElement === this.root) { document.exitFullscreen(); return; }
    if (this.root.classList.contains('pg-expanded')) { this.expand(false); return; }
    if (!this.narrow && this.root.requestFullscreen) this.root.requestFullscreen().catch(() => this.expand(true));
    else this.expand(true);
  }

  expand(on) {
    if (on) this.redockAll();
    this.root.classList.toggle('pg-expanded', on);
    document.documentElement.classList.toggle('pg-locked', on);
    this.layout(false);
    if (this.focused) this.focused.term.focus();
  }

  // ------------------------------------------------------------------ persistence

  save() {
    clearTimeout(this.saveTimer);
    this.saveTimer = setTimeout(() => {
      const data = {
        mode: this.mode, ratio: this.ratio, fontSize: this.fontSize,
        windows: this.windows.map((w) => ({ geom: w.geom, state: w.state, snapped: w.snapped, detached: !!w.detached, vgeom: w.vgeom || null })),
      };
      try { localStorage.setItem(this.storageKey, JSON.stringify(data)); } catch { /* storage is optional */ }
    }, 200);
  }

  load() {
    let data = null;
    try { data = JSON.parse(localStorage.getItem(this.storageKey) || 'null'); } catch { data = null; }
    this.saved = data && Array.isArray(data.windows) ? data : null;
    if (this.saved) {
      if (MODES.some((m) => m.id === this.saved.mode)) this.mode = this.saved.mode;
      if (typeof this.saved.ratio === 'number') this.ratio = clamp(this.saved.ratio, 0.25, 0.8);
      if (typeof this.saved.fontSize === 'number') this.fontSize = clamp(this.saved.fontSize, 9, 24);
    }
    if (innerWidth < NARROW) {
      // A phone: fewer pixels per character, so a shell line and vim's status line fit.
      this.defaultFontSize = 11;
      if (!(this.saved && typeof this.saved.fontSize === 'number')) this.fontSize = 11;
    }
    // On a touch screen in the narrow layout, typing into a terminal expands the playground over
    // the page, above the on-screen keyboard; the dock's button puts it back.
    this.desk.addEventListener('pointerup', (e) => {
      if (e.pointerType !== 'mouse' && this.narrow && !this.root.classList.contains('pg-expanded')) this.expand(true);
    });
    this.layout(false);
  }

  // Open the remembered windows, or `fresh` new ones the first time.
  async start(fresh = 1) {
    const saved = this.saved && this.saved.windows.length ? this.saved.windows.slice(0, 9) : null;
    if (!saved) {
      const opened = [];
      for (let i = 0; i < fresh; i++) opened.push(this.open({ focus: false }));
      if (this.windows.length) this.focus(this.windows[this.windows.length - 1], false);
      await Promise.all(opened);
      return;
    }
    const opened = [];
    for (const s of saved) {
      const g = s.geom && ['x', 'y', 'w', 'h'].every((k) => typeof s.geom[k] === 'number') ? s.geom : undefined;
      const v = s.vgeom && ['x', 'y', 'w', 'h'].every((k) => typeof s.vgeom[k] === 'number') ? s.vgeom : null;
      opened.push(this.open({ geom: g, state: s.state === 'max' ? 'max' : 'normal', snapped: typeof s.snapped === 'string' ? s.snapped : null,
                              focus: false, detached: !!s.detached && !!v, vgeom: v }));
    }
    const ws = this.windows.slice();
    saved.forEach((s, i) => { if (s.state === 'min' && ws[i]) this.minimise(ws[i]); });
    const top = this.visible().pop();
    if (top) this.focus(top, false);
    await Promise.all(opened);
  }
}
