// ycxx.org/try (#3671): Godbolt-style ~/samples explorer with CodeMirror 6 (Normal & Vim modes,
// auto-saved to the live VM), target selector, L1/L2/ASM/Engine Trace inspector, and an embedded
// bottom-split VM terminal.

import {
  HOST_TARGET,
  TARGETS,
  InteractiveTraceTerminal,
  SplitTerminal,
  allowedTargetsFor,
  defaultTargetFor,
  escapeHtml,
  formatBytes,
  formatNs,
  highlightAsm,
  highlightDiagnostics,
  highlightIr,
  highlightWat,
  renderStageCode,
  runCompilerInVm,
  saveSampleToVm,
  shellQuote,
} from './compiler-explorer.js';

function renderBreadcrumb(path) {
  const parts = path.split('/');
  const segs = ['<span class="sb-bc-root">~/samples</span>'];
  const acc = [];
  for (let i = 0; i < parts.length; i += 1) {
    acc.push(parts[i]);
    segs.push('<span class="sb-bc-sep" aria-hidden="true">/</span>');
    if (i < parts.length - 1) {
      const dir = escapeHtml(acc.join('/'));
      segs.push(`<button type="button" class="sb-bc-dir" data-bc-dir="${dir}">${escapeHtml(parts[i])}</button>`);
    } else {
      segs.push(`<span class="sb-bc-file">${escapeHtml(parts[i])}</span>`);
    }
  }
  return segs.join('');
}

const YCXX_BUILD_KEYWORDS = new Set([
  'cpp', 'library', 'executable', 'test', 'package', 'target', 'module', 'sources', 'headers',
  'public_include_dirs', 'include_dirs', 'deps', 'defines', 'flags', 'cflags', 'cxxflags',
  'ldflags', 'std', 'output', 'name', 'true', 'false', 'glob', 'exclude',
]);

function makeBuildYcxxLang(StreamLanguage) {
  return StreamLanguage.define({
    token(stream) {
      if (stream.eatSpace()) return null;
      if (stream.match(/^#.*/)) return 'comment';
      if (stream.match(/^"(?:\\.|[^"\\])*"/) || stream.match(/^'(?:\\.|[^'\\])*'/)) return 'string';
      if (stream.match(/^\d+(?:\.\d+)?/)) return 'number';
      if (stream.match(/^[A-Za-z_][\w-]*/)) {
        return YCXX_BUILD_KEYWORDS.has(stream.current()) ? 'keyword' : 'variableName';
      }
      stream.next();
      return null;
    },
  });
}

function outcomeBadge(outcome) {
  if (!outcome) return '';
  const cls = outcome === 'reused' ? 'sb-oc-hit'
    : outcome === 'cutoff' ? 'sb-oc-cut'
    : outcome === 'failed' ? 'sb-oc-err'
    : 'sb-oc-run';
  return `<span class="sb-oc ${cls}">${escapeHtml(outcome)}</span>`;
}

export function initSamplesBrowser(root, { getVm, engine, getBridge } = {}) {
  if (!root) return null;

  const url = root.dataset.samplesUrl;
  const repoUrl = root.dataset.repoUrl || '';
  const treeEl = root.querySelector('.sb-tree');
  const filterEl = root.querySelector('.sb-filter');
  const countEl = root.querySelector('.sb-count');
  const noMatchEl = root.querySelector('.sb-no-match');
  const bcEl = root.querySelector('.sb-bc');
  const descEl = root.querySelector('.sb-desc');
  const statsEl = root.querySelector('.sb-stats');
  const editorHost = root.querySelector('.sb-editor-host');
  const saveStateEl = root.querySelector('.sb-save-state');
  const autoSaveChk = root.querySelector('[data-sb-autosave]');
  const saveBtn = root.querySelector('[data-sb-save]');
  const resetBtn = root.querySelector('[data-sb-reset]');
  const copyBtn = root.querySelector('[data-sb-copy]');
  const ghLink = root.querySelector('[data-sb-gh]');
  const filesToggleBtn = root.querySelector('[data-sb-files]');
  const termToggleBtn = root.querySelector('[data-sb-term]');
  const layoutBtn = root.querySelector('[data-sb-layout]');
  const fullscreenBtn = root.querySelector('[data-sb-fullscreen]');
  const workEl = root.querySelector('.sb-work');
  const splitterEl = root.querySelector('.sb-splitter');
  const keymapBtns = [...root.querySelectorAll('[data-sb-keymap]')];

  const targetSel = root.querySelector('.sb-target');
  const actBtns = Object.fromEntries(
    [...root.querySelectorAll('[data-sb-act]')].map((b) => [b.dataset.sbAct, b]),
  );

  const tabBtns = [...root.querySelectorAll('[data-sb-tab]')];
  const runStatusEl = root.querySelector('.sb-run-status');
  const fnBarEl = root.querySelector('.sb-fn-bar');
  const fnSelEl = root.querySelector('.sb-fn-select');
  const fnMetaEl = root.querySelector('.sb-fn-meta');
  const inspectBodyEl = root.querySelector('.sb-inspect-body');
  const itraceWrap = root.querySelector('.sb-itrace');
  const itraceWatchChk = root.querySelector('[data-sb-itrace-watch]');
  const itraceRestartBtn = root.querySelector('[data-sb-itrace-restart]');
  const itraceStopBtn = root.querySelector('[data-sb-itrace-stop]');
  const itraceWideBtn = root.querySelector('[data-sb-itrace-wide]');
  const itraceFontBtns = [...root.querySelectorAll('[data-sb-itrace-font]')];
  const fileRevs = new Map();
  const getFileRev = (path) => fileRevs.get(path) || 0;
  const bumpFileRev = (path) => {
    if (!path) return 0;
    const next = getFileRev(path) + 1;
    fileRevs.set(path, next);
    return next;
  };
  const interactiveTrace = new InteractiveTraceTerminal(itraceWrap, {
    getVm,
    engine,
    onActivity: (path) => { bumpFileRev(path || activePath); },
  });

  const termWrap = root.querySelector('.sb-term');
  const splitTerm = new SplitTerminal(termWrap, { getVm, engine });
  let sidebarAutoCollapsed = false;

  const fileNodes = [...treeEl.querySelectorAll('.sb-file')];
  const dirNodes = [...treeEl.querySelectorAll('.sb-dir')];
  const totalFiles = fileNodes.length;
  const savedOpen = new WeakMap();
  for (const d of dirNodes) savedOpen.set(d, d.dataset.open === 'true');

  let activePath = root.dataset.active || '';
  let activeEntry = null;
  let manifestPromise = null;
  let manifestData = null;

  // Per-file editor buffers and save state
  const buffers = new Map();
  const dirtyPaths = new Set();
  const unsavedPaths = new Set();
  let saveTimer = null;
  let savingPromise = Promise.resolve();
  let autoSave = true;
  try {
    if (localStorage.getItem('ycxx-samples-autosave') === 'false') autoSave = false;
  } catch { /* optional */ }
  if (autoSaveChk) autoSaveChk.checked = autoSave;

  // Full-bleed breakout on desktop so the Explorer isn't squeezed beside the 264 px docs sidebar.
  const samplesSec = root.closest('#samples');
  function isFullscreen() {
    return document.fullscreenElement === root || root.classList.contains('sb-fs');
  }
  function placeFullBleed() {
    if (!samplesSec) return;
    if (window.innerWidth < 861 || isFullscreen()) {
      samplesSec.style.removeProperty('--sb-bleed-left');
      samplesSec.style.removeProperty('--sb-bleed-width');
      return;
    }
    const secRect = samplesSec.getBoundingClientRect();
    const vw = document.documentElement.clientWidth;
    const pad = 20;
    const width = Math.min(vw - pad * 2, 1680);
    const desiredLeft = Math.round((vw - width) / 2);
    samplesSec.style.setProperty('--sb-bleed-left', `${Math.round(desiredLeft - secRect.left)}px`);
    samplesSec.style.setProperty('--sb-bleed-width', `${Math.round(width)}px`);
  }
  placeFullBleed();

  // Auto-detaching, movable, resizable, minimizable/maximizable viewport window on desktop (>= 861px).
  const viewportWin = (() => {
    const MIN_W = 540;
    const MIN_H = 360;
    const STORAGE_KEY = 'ycxx-samples-wingeom';
    let detached = false;
    let state = 'normal'; // 'normal' | 'max' | 'min'
    let userDocked = false;
    let userPositioned = false;
    let geom = null; // { x, y, w, h }

    try {
      const saved = JSON.parse(localStorage.getItem(STORAGE_KEY) || 'null');
      if (saved && typeof saved.x === 'number' && typeof saved.y === 'number' &&
          typeof saved.w === 'number' && typeof saved.h === 'number') {
        geom = saved;
      }
    } catch { /* optional */ }

    const placeholder = document.createElement('div');
    placeholder.className = 'sb-placeholder';
    placeholder.hidden = true;
    root.parentNode?.insertBefore(placeholder, root);

    const winbar = document.createElement('div');
    winbar.className = 'sb-winbar';
    winbar.innerHTML =
      '<div class="sb-winbar-left">' +
        '<span class="sb-winbar-dot" aria-hidden="true"></span>' +
        '<span class="sb-winbar-title">Samples Explorer</span>' +
        '<span class="sb-winbar-file"></span>' +
        '<span class="sb-winbar-badge">inline</span>' +
      '</div>' +
      '<div class="sb-winbar-btns">' +
        '<button type="button" class="sb-wb sb-wb-dock" data-sb-wact="dock" title="Pop out into a movable viewport window">Float</button>' +
        '<button type="button" class="sb-wb" data-sb-wact="min" title="Minimize to corner dock" aria-label="Minimize">&minus;</button>' +
        '<button type="button" class="sb-wb" data-sb-wact="max" title="Maximize to viewport" aria-label="Maximize">&#9633;</button>' +
      '</div>';
    root.prepend(winbar);

    const fileEl = winbar.querySelector('.sb-winbar-file');
    const badgeEl = winbar.querySelector('.sb-winbar-badge');
    const dockBtn = winbar.querySelector('[data-sb-wact="dock"]');
    const minBtn = winbar.querySelector('[data-sb-wact="min"]');
    const maxBtn = winbar.querySelector('[data-sb-wact="max"]');

    const edges = ['n', 's', 'e', 'w', 'ne', 'nw', 'se', 'sw'];
    for (const dir of edges) {
      const h = document.createElement('div');
      h.className = `sb-rz sb-rz-${dir}`;
      h.dataset.dir = dir;
      root.append(h);
    }

    const minPill = document.createElement('button');
    minPill.type = 'button';
    minPill.className = 'sb-min-pill';
    minPill.hidden = true;
    minPill.title = 'Restore Samples Explorer window';
    minPill.innerHTML =
      '<span class="sb-winbar-dot" aria-hidden="true"></span>' +
      '<span>Samples Explorer</span>' +
      '<span class="sb-min-pill-file"></span>' +
      '<span class="sb-min-pill-act">Restore</span>';
    document.body.append(minPill);
    const pillFileEl = minPill.querySelector('.sb-min-pill-file');

    function isDesktop() {
      return window.innerWidth >= 861;
    }

    function clampGeom(g) {
      const vw = document.documentElement.clientWidth;
      const vh = window.innerHeight;
      const maxW = Math.max(MIN_W, vw - 16);
      const maxH = Math.max(MIN_H, vh - 16);
      const w = Math.min(Math.max(Math.round(g.w), MIN_W), maxW);
      const h = Math.min(Math.max(Math.round(g.h), MIN_H), maxH);
      const x = Math.min(Math.max(Math.round(g.x), 120 - w), vw - 120);
      const y = Math.min(Math.max(Math.round(g.y), 0), Math.max(0, vh - 40));
      return { x, y, w, h };
    }

    function defaultGeom(inlineRect) {
      const vw = document.documentElement.clientWidth;
      const vh = window.innerHeight;
      const pad = 14;
      const w = Math.min(vw - pad * 2, Math.max(inlineRect?.width || 1280, 960), 1560);
      const h = Math.min(vh - pad * 2, Math.max(inlineRect?.height || 680, 560), 860);
      return clampGeom({ x: (vw - w) / 2, y: pad, w, h });
    }

    function saveGeom() {
      if (!geom) return;
      try { localStorage.setItem(STORAGE_KEY, JSON.stringify(geom)); } catch { /* optional */ }
    }

    function notifyLayout() {
      cmView?.requestMeasure();
      if (activeTab === 'interactive') interactiveTrace.scheduleFit(true);
      if (splitTerm.isOpen()) splitTerm._scheduleFit(true);
    }

    function applyGeometry() {
      if (!detached) {
        root.style.removeProperty('left');
        root.style.removeProperty('top');
        root.style.removeProperty('width');
        root.style.removeProperty('height');
        root.classList.remove('sb-win', 'sb-win-max', 'sb-win-min');
        minPill.hidden = true;
        badgeEl.textContent = 'inline';
        dockBtn.textContent = 'Float';
        dockBtn.title = 'Pop out into a movable viewport window';
        maxBtn.innerHTML = '&#9633;';
        maxBtn.title = 'Maximize to viewport';
        return;
      }

      root.classList.add('sb-win');
      root.classList.toggle('sb-win-max', state === 'max');
      root.classList.toggle('sb-win-min', state === 'min');
      minPill.hidden = state !== 'min';
      badgeEl.textContent = state === 'max' ? 'maximized' : 'viewport window';
      dockBtn.textContent = 'Dock';
      dockBtn.title = 'Re-attach inline in the page';
      maxBtn.innerHTML = state === 'max' ? '&#10064;' : '&#9633;';
      maxBtn.title = state === 'max' ? 'Restore window size' : 'Maximize to viewport';

      if (state === 'max') {
        const pad = 10;
        root.style.left = `${pad}px`;
        root.style.top = `${pad}px`;
        root.style.width = `${Math.max(MIN_W, document.documentElement.clientWidth - pad * 2)}px`;
        root.style.height = `${Math.max(MIN_H, window.innerHeight - pad * 2)}px`;
      } else {
        geom = clampGeom(geom || defaultGeom());
        root.style.left = `${geom.x}px`;
        root.style.top = `${geom.y}px`;
        root.style.width = `${geom.w}px`;
        root.style.height = `${geom.h}px`;
      }
      requestAnimationFrame(notifyLayout);
    }

    function detach({ explicit = false, initialGeom = null } = {}) {
      if (detached || !isDesktop() || isFullscreen()) return;
      const rect = root.getBoundingClientRect();
      placeholder.style.height = `${Math.max(420, Math.round(rect.height))}px`;
      placeholder.hidden = false;
      detached = true;
      if (explicit) userDocked = false;
      if (initialGeom) {
        geom = clampGeom(initialGeom);
      } else if (!geom) {
        geom = defaultGeom(rect);
      }
      applyGeometry();
    }

    function dock({ explicit = false } = {}) {
      if (!detached) return;
      detached = false;
      state = 'normal';
      if (explicit) {
        userDocked = true;
        userPositioned = false;
      }
      placeholder.hidden = true;
      placeholder.style.removeProperty('height');
      applyGeometry();
      placeFullBleed();
      requestAnimationFrame(notifyLayout);
    }

    function toggleMax() {
      if (!isDesktop() || isFullscreen()) return;
      if (!detached) detach({ explicit: true });
      state = state === 'max' ? 'normal' : 'max';
      userPositioned = true;
      applyGeometry();
    }

    function minimize() {
      if (!isDesktop() || isFullscreen()) return;
      if (!detached) detach({ explicit: true });
      state = 'min';
      userPositioned = true;
      applyGeometry();
    }

    function restore() {
      if (!detached) return;
      state = 'normal';
      applyGeometry();
    }

    dockBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      if (detached) dock({ explicit: true });
      else detach({ explicit: true });
    });
    minBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      if (state === 'min') restore();
      else minimize();
    });
    maxBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      toggleMax();
    });
    minPill.addEventListener('click', () => restore());
    winbar.addEventListener('dblclick', (e) => {
      if (e.target.closest('button')) return;
      toggleMax();
    });

    // Drag to move (detaches automatically if dragged while inline)
    winbar.addEventListener('pointerdown', (e) => {
      if (e.button !== 0 || e.target.closest('button') || !isDesktop() || isFullscreen()) return;
      e.preventDefault();
      if (!detached) {
        const rect = root.getBoundingClientRect();
        detach({ explicit: true, initialGeom: { x: rect.left, y: Math.max(0, rect.top), w: rect.width, h: Math.min(rect.height, window.innerHeight - 24) } });
      } else if (state === 'max') {
        const ratio = e.clientX / Math.max(1, document.documentElement.clientWidth);
        state = 'normal';
        geom = clampGeom(geom || defaultGeom());
        geom.x = Math.round(e.clientX - geom.w * ratio);
        geom.y = Math.max(0, e.clientY - 16);
        applyGeometry();
      }
      userPositioned = true;
      const startX = e.clientX;
      const startY = e.clientY;
      const orig = { ...geom };
      root.classList.add('sb-win-moving');
      winbar.setPointerCapture(e.pointerId);
      const onMove = (ev) => {
        geom = clampGeom({ x: orig.x + (ev.clientX - startX), y: orig.y + (ev.clientY - startY), w: orig.w, h: orig.h });
        root.style.left = `${geom.x}px`;
        root.style.top = `${geom.y}px`;
      };
      const onUp = (ev) => {
        root.classList.remove('sb-win-moving');
        try { winbar.releasePointerCapture(ev.pointerId); } catch { /* ignore */ }
        winbar.removeEventListener('pointermove', onMove);
        winbar.removeEventListener('pointerup', onUp);
        winbar.removeEventListener('pointercancel', onUp);
        saveGeom();
      };
      winbar.addEventListener('pointermove', onMove);
      winbar.addEventListener('pointerup', onUp);
      winbar.addEventListener('pointercancel', onUp);
    });

    // 8-edge resize handles
    root.addEventListener('pointerdown', (e) => {
      const handle = e.target.closest('.sb-rz');
      if (!handle || e.button !== 0 || !detached || state !== 'normal' || isFullscreen()) return;
      e.preventDefault();
      userPositioned = true;
      const dir = handle.dataset.dir;
      const startX = e.clientX;
      const startY = e.clientY;
      const orig = { ...geom };
      root.classList.add('sb-win-moving');
      handle.setPointerCapture(e.pointerId);
      const onMove = (ev) => {
        const dx = ev.clientX - startX;
        const dy = ev.clientY - startY;
        const vw = document.documentElement.clientWidth;
        const vh = window.innerHeight;
        let { x, y, w, h } = orig;
        if (dir.includes('e')) w = Math.min(Math.max(orig.w + dx, MIN_W), vw - orig.x - 4);
        if (dir.includes('s')) h = Math.min(Math.max(orig.h + dy, MIN_H), vh - orig.y - 4);
        if (dir.includes('w')) {
          const nw = Math.min(Math.max(orig.w - dx, MIN_W), orig.x + orig.w - 4);
          x = orig.x + (orig.w - nw);
          w = nw;
        }
        if (dir.includes('n')) {
          const nh = Math.min(Math.max(orig.h - dy, MIN_H), orig.y + orig.h - 4);
          y = orig.y + (orig.h - nh);
          h = nh;
        }
        geom = { x: Math.round(x), y: Math.round(y), w: Math.round(w), h: Math.round(h) };
        root.style.left = `${geom.x}px`;
        root.style.top = `${geom.y}px`;
        root.style.width = `${geom.w}px`;
        root.style.height = `${geom.h}px`;
      };
      const onUp = (ev) => {
        root.classList.remove('sb-win-moving');
        try { handle.releasePointerCapture(ev.pointerId); } catch { /* ignore */ }
        handle.removeEventListener('pointermove', onMove);
        handle.removeEventListener('pointerup', onUp);
        handle.removeEventListener('pointercancel', onUp);
        saveGeom();
        notifyLayout();
      };
      handle.addEventListener('pointermove', onMove);
      handle.addEventListener('pointerup', onUp);
      handle.addEventListener('pointercancel', onUp);
    });

    // Auto-detach when scrolling to #samples; smoothly re-dock above #samples unless manually moved/min/max
    function onScroll() {
      if (!isDesktop() || isFullscreen()) return;
      if (!detached) {
        if (userDocked) return;
        const top = root.getBoundingClientRect().top;
        if (top <= 16) detach();
      } else if (!userPositioned && state === 'normal') {
        const top = placeholder.getBoundingClientRect().top;
        if (top > 48) dock();
      }
    }

    window.addEventListener('scroll', onScroll, { passive: true });
    window.addEventListener('resize', () => {
      if (!isDesktop()) {
        if (detached) dock();
      } else if (detached) {
        applyGeometry();
      }
      placeFullBleed();
      if (activeTab === 'interactive') interactiveTrace.scheduleFit(true);
    });
    document.addEventListener('keydown', (e) => {
      if (e.key === 'Escape' && detached && state === 'max' &&
          !e.target?.closest?.('.cm-editor, .sb-itrace-body, .sb-term-body')) {
        restore();
      }
    });

    // Run once on load in case the page opened scrolled to #samples
    requestAnimationFrame(onScroll);

    return {
      setFile(path) {
        const label = path || '';
        if (fileEl) fileEl.textContent = label ? `· ${label}` : '';
        if (pillFileEl) pillFileEl.textContent = label;
      },
      detach,
      dock,
      minimize,
      restore,
      toggleMax,
      isDetached: () => detached,
    };
  })();
  if (activePath) viewportWin.setFile(activePath);

  // Inspector state
  const defaultEmptyHtml = inspectBodyEl ? inspectBodyEl.innerHTML : '';
  let activeTab = 'output';
  let lastRun = null; // { path, target, rev, action, result, runNote, wasmCanvasReady }
  let selectedFnId = '__all__';
  let selectedFnName = null;
  let busy = false;
  let refreshInFlight = false;
  let refreshQueued = false;
  let refreshSeq = 0;

  // CodeMirror 6 state
  let cmMod = null;
  let cmView = null;
  let langComp = null;
  let keymapComp = null;
  let setHighlightEffect = null;
  let buildYcxxLang = null;
  let suppressDocChange = false;
  let keymapMode = 'normal';
  try {
    if (localStorage.getItem('ycxx-samples-keymap') === 'vim') keymapMode = 'vim';
  } catch { /* optional */ }

  function updateKeymapUi() {
    for (const b of keymapBtns) {
      const on = b.dataset.sbKeymap === keymapMode;
      b.classList.toggle('on', on);
      b.setAttribute('aria-pressed', String(on));
    }
  }
  updateKeymapUi();

  function syncSaveButton() {
    if (!saveBtn) return;
    saveBtn.hidden = !unsavedPaths.has(activePath);
  }

  function setSaveState(state, text) {
    if (!saveStateEl) return;
    saveStateEl.dataset.state = state;
    saveStateEl.textContent = text;
  }

  function setRunStatus(status, text) {
    if (!runStatusEl) return;
    runStatusEl.dataset.status = status;
    runStatusEl.textContent = text;
  }

  function updateDirtyIndicators() {
    for (const li of fileNodes) {
      li.classList.toggle('sb-dirty', dirtyPaths.has(li.dataset.file));
    }
    if (resetBtn) resetBtn.hidden = !dirtyPaths.has(activePath);
  }

  function currentSource() {
    if (cmView) return cmView.state.doc.toString();
    if (buffers.has(activePath)) return buffers.get(activePath);
    if (activeEntry?.raw != null) return activeEntry.raw;
    return [...editorHost.querySelectorAll('.sb-lc')].map((el) => el.textContent).join('\n') + '\n';
  }

  function highlightEditorLines(startLine, endLine) {
    if (!cmView || !setHighlightEffect) return;
    const total = cmView.state.doc.lines;
    if (!startLine || startLine < 1 || startLine > total) {
      cmView.dispatch({ effects: setHighlightEffect.of(null) });
      return;
    }
    const clampedEnd = Math.min(total, Math.max(startLine, endLine || startLine));
    const lineObj = cmView.state.doc.line(startLine);
    cmView.dispatch({
      effects: setHighlightEffect.of({ from: startLine, to: clampedEnd }),
    });
    // Scroll only CodeMirror's own scroller (EditorView.scrollIntoView can scroll the outer page).
    try {
      const block = cmView.lineBlockAt(lineObj.from);
      const scroller = cmView.scrollDOM;
      const targetTop = Math.max(0, block.top - scroller.clientHeight / 3);
      scroller.scrollTop = targetTop;
    } catch { /* line geometry unavailable */ }
  }

  const inFlightSaves = new Map();
  const pendingSaves = new Set();

  async function flushSave(path = activePath, { skipRefresh = false } = {}) {
    if (saveTimer) {
      clearTimeout(saveTimer);
      saveTimer = null;
    }
    if (!path || !buffers.has(path) || !getVm) return;
    if (inFlightSaves.has(path)) {
      pendingSaves.add(path);
      return inFlightSaves.get(path);
    }
    const text = buffers.get(path);
    setSaveState('saving', 'saving to VM…');
    const op = saveSampleToVm(getVm, path, text)
      .then(() => {
        unsavedPaths.delete(path);
        bumpFileRev(path);
        if (path === activePath && !pendingSaves.has(path)) {
          setSaveState('saved', 'saved to VM');
          syncSaveButton();
          if (!skipRefresh && (activeTab === 'l1' || activeTab === 'l2' || activeTab === 'asm' || activeTab === 'trace' ||
              (activeTab === 'output' && lastRun?.path === path))) {
            refreshInspectorInBackground();
          }
        }
      })
      .catch((err) => {
        if (path === activePath) setSaveState('error', `save failed: ${err.message}`);
      })
      .finally(() => {
        inFlightSaves.delete(path);
        if (pendingSaves.delete(path)) flushSave(path);
      });
    inFlightSaves.set(path, op);
    savingPromise = savingPromise.then(() => op, () => op);
    return op;
  }

  function scheduleSave(path) {
    unsavedPaths.add(path);
    if (saveTimer) {
      clearTimeout(saveTimer);
      saveTimer = null;
    }
    if (!autoSave) {
      setSaveState('pending', 'unsaved (⌘S / :w)');
      syncSaveButton();
      return;
    }
    setSaveState('pending', 'modified · saving…');
    syncSaveButton();
    saveTimer = setTimeout(() => {
      saveTimer = null;
      flushSave(path);
    }, 600);
  }

  function langExtFor(ext) {
    if (!cmMod) return [];
    if (['cpp', 'cc', 'cxx', 'cppm', 'ixx', 'h', 'hpp', 'hh'].includes(ext)) return cmMod.cpp();
    if (ext === 'md') return cmMod.markdown();
    if (ext === 'ycxx' && buildYcxxLang) return buildYcxxLang;
    return [];
  }

  function keymapExtFor(mode) {
    if (!cmMod) return [];
    return mode === 'vim' ? [cmMod.vim()] : [];
  }

  async function mountCodeMirror(initialText, ext) {
    if (!cmMod) {
      const modUrl = new URL('../assets/vendor/codemirror/codemirror.mjs', location.href).href;
      cmMod = await import(modUrl);
      buildYcxxLang = makeBuildYcxxLang(cmMod.StreamLanguage);

      // Wire Vim `:w` to flush immediately to the VM.
      try {
        cmMod.Vim?.defineEx?.('write', 'w', () => { flushSave(activePath); });
      } catch { /* optional */ }
    }
    if (cmView) return cmView;

    langComp = new cmMod.Compartment();
    keymapComp = new cmMod.Compartment();
    setHighlightEffect = cmMod.StateEffect.define();

    const hlLineDeco = cmMod.Decoration.line({ class: 'cm-sb-hl' });
    const highlightField = cmMod.StateField.define({
      create() { return cmMod.Decoration.none; },
      update(decos, tr) {
        for (const e of tr.effects) {
          if (e.is(setHighlightEffect)) {
            if (!e.value) return cmMod.Decoration.none;
            const builder = new cmMod.RangeSetBuilder();
            const from = Math.max(1, e.value.from);
            const to = Math.min(tr.state.doc.lines, e.value.to);
            for (let ln = from; ln <= to; ln += 1) {
              builder.add(tr.state.doc.line(ln).from, tr.state.doc.line(ln).from, hlLineDeco);
            }
            return builder.finish();
          }
        }
        return tr.docChanged ? decos.map(tr.changes) : decos;
      },
      provide: (f) => cmMod.EditorView.decorations.from(f),
    });

    const t = cmMod.tags;
    const siteHighlight = cmMod.HighlightStyle.define([
      { tag: [t.keyword, t.controlKeyword, t.operatorKeyword, t.definitionKeyword, t.moduleKeyword, t.modifier], color: 'var(--code-k)' },
      { tag: [t.typeName, t.standard(t.typeName), t.bool], color: 'var(--code-k)' },
      { tag: [t.processingInstruction, t.meta], color: 'var(--code-k)' },
      { tag: [t.string, t.character, t.special(t.string), t.regexp], color: 'var(--code-s)' },
      { tag: [t.number, t.integer, t.float], color: 'var(--code-s)' },
      { tag: [t.comment, t.lineComment, t.blockComment, t.docComment], color: 'var(--code-c)', fontStyle: 'italic' },
      { tag: [t.function(t.variableName), t.function(t.propertyName), t.definition(t.variableName)], color: 'var(--code-f)' },
      { tag: [t.className, t.namespace, t.macroName, t.attributeName], color: 'var(--code-v)' },
      { tag: [t.heading], color: 'var(--code-k)', fontWeight: '700' },
      { tag: [t.link, t.url], color: 'var(--accent)' },
      { tag: [t.monospace], color: 'var(--code-s)' },
    ]);

    const editorTheme = cmMod.EditorView.theme({
      '&': {
        height: '100%',
        backgroundColor: 'var(--code-bg)',
        color: 'var(--fg)',
        fontFamily: 'var(--mono)',
        fontSize: '12.5px',
      },
      '.cm-scroller': {
        overflow: 'auto',
        fontFamily: 'var(--mono)',
        lineHeight: '1.62',
      },
      '.cm-content': {
        padding: '10px 0',
        caretColor: 'var(--accent)',
      },
      '.cm-gutters': {
        backgroundColor: 'var(--surface)',
        color: 'var(--faint)',
        borderRight: '1px solid var(--rule)',
        fontVariantNumeric: 'tabular-nums',
      },
      '.cm-activeLineGutter': {
        backgroundColor: 'color-mix(in srgb, var(--accent) 10%, transparent)',
        color: 'var(--fg)',
      },
      '.cm-activeLine': {
        backgroundColor: 'color-mix(in srgb, var(--fg) 3.5%, transparent)',
      },
      '.cm-cursor, .cm-dropCursor': {
        borderLeftColor: 'var(--accent)',
        borderLeftWidth: '2px',
      },
      '&.cm-focused .cm-selectionBackground, .cm-selectionBackground': {
        backgroundColor: 'color-mix(in srgb, var(--accent) 22%, transparent)',
      },
      '.cm-panels': {
        backgroundColor: 'var(--surface)',
        color: 'var(--fg)',
        borderTop: '1px solid var(--rule)',
      },
      '.cm-vim-panel': {
        padding: '4px 10px',
        fontFamily: 'var(--mono)',
        fontSize: '12px',
      },
      '.cm-vim-panel input': {
        color: 'var(--fg)',
        fontFamily: 'var(--mono)',
      },
    });

    const customKeys = cmMod.keymap.of([
      {
        key: 'Mod-s',
        run: () => {
          flushSave(activePath);
          return true;
        },
      },
      {
        key: 'Mod-Enter',
        run: () => {
          triggerPrimaryAction();
          return true;
        },
      },
    ]);

    const state = cmMod.EditorState.create({
      doc: initialText,
      extensions: [
        keymapComp.of(keymapExtFor(keymapMode)),
        cmMod.lineNumbers(),
        cmMod.highlightActiveLineGutter(),
        cmMod.highlightSpecialChars(),
        cmMod.history(),
        cmMod.foldGutter(),
        cmMod.drawSelection(),
        cmMod.EditorState.allowMultipleSelections.of(true),
        cmMod.indentOnInput(),
        cmMod.bracketMatching(),
        cmMod.closeBrackets(),
        cmMod.rectangularSelection(),
        cmMod.crosshairCursor(),
        cmMod.highlightActiveLine(),
        cmMod.highlightSelectionMatches(),
        cmMod.syntaxHighlighting(siteHighlight),
        editorTheme,
        highlightField,
        langComp.of(langExtFor(ext)),
        customKeys,
        cmMod.keymap.of([
          ...cmMod.closeBracketsKeymap,
          ...cmMod.defaultKeymap,
          ...cmMod.searchKeymap,
          ...cmMod.historyKeymap,
          ...cmMod.foldKeymap,
          cmMod.indentWithTab,
        ]),
        cmMod.EditorView.updateListener.of((update) => {
          if (!update.docChanged || suppressDocChange) return;
          const text = update.state.doc.toString();
          buffers.set(activePath, text);
          const orig = activeEntry?.raw ?? '';
          if (text !== orig) dirtyPaths.add(activePath);
          else dirtyPaths.delete(activePath);
          updateDirtyIndicators();
          scheduleSave(activePath);
        }),
      ],
    });

    editorHost.innerHTML = '';
    cmView = new cmMod.EditorView({ state, parent: editorHost });
    return cmView;
  }

  function setEditorContent(text, ext) {
    if (!cmView) return;
    suppressDocChange = true;
    cmView.dispatch({
      changes: { from: 0, to: cmView.state.doc.length, insert: text },
      effects: [
        langComp.reconfigure(langExtFor(ext)),
        setHighlightEffect.of(null),
      ],
    });
    cmView.scrollDOM.scrollTop = 0;
    cmView.scrollDOM.scrollLeft = 0;
    suppressDocChange = false;
  }

  function loadManifest() {
    if (!manifestPromise) {
      manifestPromise = fetch(new URL(url, location.href).href)
        .then((r) => {
          if (!r.ok) throw new Error(`HTTP ${r.status}`);
          return r.json();
        })
        .then((d) => {
          manifestData = d;
          return d;
        })
        .catch((err) => {
          manifestPromise = null;
          throw err;
        });
    }
    return manifestPromise;
  }

  // ---- File tree navigation & filtering ---------------------------------------------------------

  function setDirOpen(dirLi, open, { persist = true } = {}) {
    dirLi.dataset.open = open ? 'true' : 'false';
    const btn = dirLi.querySelector(':scope > .sb-dir-btn');
    const branch = dirLi.querySelector(':scope > .sb-branch');
    if (btn) btn.setAttribute('aria-expanded', String(open));
    if (branch) branch.hidden = !open;
    if (persist) savedOpen.set(dirLi, open);
  }

  function expandAncestors(filePath, { persist = true } = {}) {
    const parts = filePath.split('/');
    for (let i = 1; i < parts.length; i += 1) {
      const dirPath = parts.slice(0, i).join('/');
      const dirLi = dirNodes.find((d) => d.dataset.dir === dirPath);
      if (dirLi) setDirOpen(dirLi, true, { persist });
    }
  }

  function markActive(filePath) {
    activePath = filePath;
    root.dataset.active = filePath;
    for (const li of fileNodes) {
      const btn = li.querySelector('.sb-file-btn');
      const on = li.dataset.file === filePath;
      btn.classList.toggle('on', on);
      btn.setAttribute('aria-current', on ? 'true' : 'false');
    }
  }

  function configureControlsForEntry(entry) {
    const meta = entry.try || {};
    const actions = meta.actions || [];
    const allowed = allowedTargetsFor(meta);
    const defTarget = defaultTargetFor(meta);
    const isHostOnly = meta.targets === 'host';
    const isWasmOnly = Array.isArray(meta.targets) && meta.targets.every((x) => x.startsWith('wasm'));

    // Populate target selector (show all targets; explain why disabled ones aren't available).
    targetSel.innerHTML = '';
    for (const t of TARGETS) {
      const opt = document.createElement('option');
      opt.value = t.id;
      const ok = allowed.includes(t.id);
      opt.disabled = !ok;
      if (ok) {
        opt.textContent = t.label;
      } else if (isHostOnly) {
        opt.textContent = `${t.id} (freestanding / WASI runtime sample)`;
      } else if (isWasmOnly) {
        opt.textContent = `${t.id} (Wasm sample)`;
      } else {
        opt.textContent = `${t.id} (not configured for this sample)`;
      }
      targetSel.append(opt);
    }
    targetSel.value = defTarget;
    targetSel.disabled = actions.length === 0 || (actions.length === 1 && actions[0] === 'project');
    targetSel.title = isHostOnly
      ? 'Cross-compile to x86_64-pc-linux-gnu (runs via box64), x86_64-linux-ycxx (runs via box64), or arm64-apple-darwin (compile + ASM + Mach-O download).'
      : '';

    const primary = actions[0] || '';
    for (const [name, btn] of Object.entries(actBtns)) {
      const show = actions.includes(name);
      btn.hidden = !show;
      btn.classList.toggle('sb-act-pri', name === primary);
    }
    syncRunButtonWithTarget();
  }

  function syncRunButtonWithTarget() {
    const runBtn = actBtns.run;
    if (!runBtn || runBtn.hidden) return;
    const target = targetSel.value;
    const canRun =
      target === HOST_TARGET ||
      target === 'aarch64-linux-ycxx' ||
      target === 'x86_64-pc-linux-gnu' ||
      target === 'x86_64-linux-ycxx' ||
      target === 'wasm32-unknown-unknown' ||
      target === 'wasm64-unknown-unknown';
    const isBox64 = target === 'x86_64-pc-linux-gnu' || target === 'x86_64-linux-ycxx';
    runBtn.disabled = !canRun || busy;
    runBtn.title = canRun
      ? (target.startsWith('wasm')
        ? 'Compile to WebAssembly and run in your browser'
        : (isBox64
          ? 'Cross-compile to x86_64 Linux ELF and run transparently via binfmt_misc + box64'
          : 'Compile and run in the explorer split terminal'))
      : `Cross-target ${target} cannot execute on Linux; use Compile to inspect L1/L2/ASM and download the object file`;
  }

  async function selectFile(filePath, { scrollTree = false, updateHash = false } = {}) {
    if (!filePath) return false;
    if (saveTimer && activePath && activePath !== filePath) {
      await flushSave(activePath);
    }
    expandAncestors(filePath);
    markActive(filePath);
    if (scrollTree) {
      treeEl.querySelector('.sb-file-btn.on')?.scrollIntoView({ block: 'nearest' });
    }
    let data;
    try {
      data = await loadManifest();
    } catch (err) {
      descEl.textContent = `Could not load ${filePath}: ${err.message}`;
      return false;
    }
    const entry = data.files?.[filePath];
    if (!entry) return false;
    if (activePath !== filePath) return true;

    activeEntry = entry;
    viewportWin.setFile(entry.path);
    bcEl.innerHTML = renderBreadcrumb(entry.path);
    descEl.innerHTML = entry.shows_html;
    statsEl.textContent = `${entry.lang} · ${entry.lines} ${entry.lines === 1 ? 'line' : 'lines'} · ${formatBytes(entry.bytes)}`;
    if (ghLink && repoUrl) ghLink.href = `${repoUrl}/${entry.path}`;
    configureControlsForEntry(entry);

    const text = buffers.has(filePath) ? buffers.get(filePath) : entry.raw;
    if (cmView) {
      setEditorContent(text, entry.ext);
    } else {
      mountCodeMirror(text, entry.ext).catch((err) => {
        console.warn('CodeMirror did not load; falling back to static view', err);
      });
    }
    updateDirtyIndicators();
    if (unsavedPaths.has(filePath)) {
      setSaveState('pending', autoSave ? 'modified · saving…' : 'unsaved (⌘S / :w)');
    } else {
      setSaveState(dirtyPaths.has(filePath) ? 'saved' : 'synced', dirtyPaths.has(filePath) ? 'saved to VM' : 'synced with VM');
    }
    syncSaveButton();

    if (updateHash && location.hash.startsWith('#sample=')) {
      history.replaceState(null, '', `#sample=${encodeURIComponent(entry.path)}`);
    }
    if (activeTab === 'interactive') {
      launchInteractiveTrace({ force: false });
    } else if (activeTab === 'l1' || activeTab === 'l2' || activeTab === 'asm' || activeTab === 'trace') {
      if (isInspectorStale(activeTab)) {
        renderInspector();
        refreshInspectorInBackground();
      } else {
        renderInspector();
      }
    } else if (lastRun && lastRun.path !== entry.path) {
      renderInspector();
    }
    return true;
  }

  // ---- Inspector rendering ----------------------------------------------------------------------

  function isCompilableEntry(entry) {
    return Boolean(entry?.try?.actions?.includes('compile'));
  }

  function isInspectorStale(tabName = activeTab) {
    if (!activeEntry || !isCompilableEntry(activeEntry)) return false;
    const target = targetSel.value || defaultTargetFor(activeEntry.try || {});
    if (!lastRun) return true;
    if (lastRun.path !== activeEntry.path) return true;
    if (lastRun.target !== target) return true;
    if (lastRun.rev !== getFileRev(activeEntry.path)) return true;
    if ((tabName === 'l1' || tabName === 'l2' || tabName === 'asm') &&
        (lastRun.action === 'syntax' || lastRun.action === 'policy')) {
      return true;
    }
    return false;
  }

  async function launchInteractiveTrace({ force = false } = {}) {
    if (!activeEntry && activePath) await selectFile(activePath);
    if (!activeEntry) return;
    if (autoSave) await flushSave(activePath, { skipRefresh: true });
    const target = targetSel.value || defaultTargetFor(activeEntry.try || {});
    const watch = itraceWatchChk ? itraceWatchChk.checked : true;
    await interactiveTrace.launch({ entry: activeEntry, target, watch, force });
  }

  function setActiveTab(tabName) {
    activeTab = tabName;
    root.dataset.inspectTab = tabName;
    for (const b of tabBtns) {
      const on = b.dataset.sbTab === tabName;
      b.classList.toggle('on', on);
      b.setAttribute('aria-selected', String(on));
    }
    const isInteractive = tabName === 'interactive';
    if (isInteractive) {
      if (window.innerWidth > 980 && window.innerWidth < 1680 && root.dataset.sidebar === 'open') {
        root.dataset.sidebar = 'closed';
        filesToggleBtn?.setAttribute('aria-expanded', 'false');
        sidebarAutoCollapsed = true;
      }
    } else if (sidebarAutoCollapsed) {
      root.dataset.sidebar = 'open';
      filesToggleBtn?.setAttribute('aria-expanded', 'true');
      sidebarAutoCollapsed = false;
    }
    if (inspectBodyEl) inspectBodyEl.hidden = isInteractive;
    if (isInteractive) fnBarEl.hidden = true;
    interactiveTrace.setVisible(isInteractive);
    if (isInteractive) {
      launchInteractiveTrace({ force: false });
    } else {
      renderInspector();
      if ((tabName === 'l1' || tabName === 'l2' || tabName === 'asm' || tabName === 'trace') &&
          isInspectorStale(tabName)) {
        refreshInspectorInBackground();
      } else if (tabName === 'output' && lastRun?.path === activePath && isInspectorStale('output')) {
        refreshInspectorInBackground();
      }
    }
  }

  function populateFunctionPicker(functions) {
    if (!functions?.length) {
      fnBarEl.hidden = true;
      fnSelEl.innerHTML = '';
      fnMetaEl.textContent = '';
      return;
    }
    fnSelEl.innerHTML = '';
    const allOpt = document.createElement('option');
    allOpt.value = '__all__';
    allOpt.textContent = `All functions (${functions.length})`;
    fnSelEl.append(allOpt);
    for (const f of functions) {
      const opt = document.createElement('option');
      opt.value = f.id;
      opt.textContent = f.label;
      fnSelEl.append(opt);
    }
    if (selectedFnId !== '__all__' && !functions.some((f) => f.id === selectedFnId)) {
      const byName = selectedFnName ? functions.find((f) => f.name === selectedFnName) : null;
      if (byName) {
        selectedFnId = byName.id;
      } else {
        // Never dump dozens of huge functions into the DOM by default: pick one function
        // (preferring main) when there are > 4 functions or large IR.
        const totalChars = functions.reduce((s, f) => s + (f.l1?.length || 0) + (f.l2?.length || 0) + (f.code?.length || 0), 0);
        if (functions.length <= 4 && totalChars <= 32 * 1024) {
          selectedFnId = '__all__';
          selectedFnName = null;
        } else {
          const mainFn = functions.find((f) => f.name === 'main');
          const picked = mainFn || functions[0];
          selectedFnId = picked.id;
          selectedFnName = picked.name;
        }
      }
    } else if (selectedFnId === '__all__') {
      const totalChars = functions.reduce((s, f) => s + (f.l1?.length || 0) + (f.l2?.length || 0) + (f.code?.length || 0), 0);
      if (functions.length > 4 || totalChars > 32 * 1024) {
        const mainFn = functions.find((f) => f.name === 'main');
        const picked = mainFn || functions[0];
        selectedFnId = picked.id;
        selectedFnName = picked.name;
      }
    }
    fnSelEl.value = selectedFnId;
  }

  function getCachedStageHtml(f, stageKey, isWasm, full = false) {
    const cacheKey = `${stageKey}:${full ? 'full' : 'prev'}`;
    if (f._cache?.[cacheKey]) return f._cache[cacheKey];
    let res;
    if (stageKey === 'l1') {
      res = renderStageCode(f.l1, highlightIr, { full, annotations: f.annotations?.l1 });
    } else if (stageKey === 'l2') {
      res = renderStageCode(f.l2, highlightIr, { full, annotations: f.annotations?.l2 });
    } else if (stageKey === 'asm') {
      if (isWasm && f.wat) {
        const metaHead = f.code ? `<span class="t-c">${escapeHtml(f.code.split('\n').map((l) => `;; ${l}`).join('\n'))}</span>\n` : '';
        const watRes = renderStageCode(f.wat, highlightWat, { full });
        res = { ...watRes, html: metaHead + watRes.html };
      } else {
        res = renderStageCode(f.code, highlightAsm, { full, annotations: f.annotations?.code });
      }
    } else {
      res = { html: '', truncated: false, totalChars: 0 };
    }
    if (!f._cache) f._cache = {};
    f._cache[cacheKey] = res;
    return res;
  }

  const expandedFull = new Set();

  function renderFunctionsStage(stageKey) {
    const fns = lastRun?.result?.parsed?.functions || [];
    const target = lastRun?.target || '';
    const isWasm = target.startsWith('wasm');

    if (!fns.length) {
      fnBarEl.hidden = true;
      if (lastRun.action === 'syntax' || lastRun.action === 'policy') {
        inspectBodyEl.innerHTML = `<div class="sb-empty"><p><code>-fsyntax-only</code> stops after the front end / policy checker — click <strong>Compile</strong> or <strong>Compile &amp; Run</strong> to inspect L1 IR, L2 IR, and assembly.</p></div>`;
        return;
      }
      if (lastRun.result.exitCode !== 0) {
        const diag = lastRun.result.parsed?.diagnostics;
        inspectBodyEl.innerHTML = diag
          ? `<div class="sb-out"><div class="sb-out-head"><span class="sb-badge sb-badge-err">Compile failed (exit ${lastRun.result.exitCode})</span><span class="sb-out-time">${Math.round(lastRun.result.wallMs)} ms</span></div><div class="sb-out-sec"><h5>Diagnostics</h5><pre class="sb-diag-pre">${highlightDiagnostics(diag)}</pre></div></div>`
          : `<div class="sb-empty"><p>Compilation failed (exit ${lastRun.result.exitCode}); check the <strong>Output</strong> tab for diagnostics.</p></div>`;
        return;
      }
      inspectBodyEl.innerHTML = `<div class="sb-empty"><p>No function ${stageKey.toUpperCase()} entries were emitted in this trace.</p></div>`;
      return;
    }

    fnBarEl.hidden = false;
    const shown = selectedFnId === '__all__' ? fns : fns.filter((f) => f.id === selectedFnId);
    const stageField = stageKey === 'asm' ? 'code' : stageKey;

    if (shown.length === 1 && shown[0].line) {
      const f = shown[0];
      fnMetaEl.innerHTML = `L${f.line}${f.endLine > f.line ? `–${f.endLine}` : ''} ${outcomeBadge(f.outcomes[stageField])}`;
    } else {
      fnMetaEl.textContent = `${fns.length} function${fns.length === 1 ? '' : 's'} · pick one to inspect`;
    }

    // If "All functions" is chosen on a large program (> 4 functions or > 48 KB total), show
    // lightweight click-to-inspect summary rows instead of injecting megabytes of HTML at once.
    const totalStageChars = shown.reduce((s, f) => s + ((stageKey === 'asm' && isWasm && f.wat ? f.wat.length : f[stageField]?.length) || 0), 0);
    if (shown.length > 4 || (shown.length > 1 && totalStageChars > 48 * 1024)) {
      const rows = shown.map((f) => {
        const len = (stageKey === 'asm' && isWasm && f.wat ? f.wat.length : f[stageField]?.length) || 0;
        const lineTag = f.line ? `L${f.line}${f.endLine > f.line ? `–${f.endLine}` : ''}` : '';
        return (
          `<button type="button" class="sb-fn-pick-row" data-fn-select="${escapeHtml(f.id)}">` +
          `<span class="sb-fn-name">${escapeHtml(f.label)}</span>` +
          `<span class="sb-fn-right">${lineTag ? `<span class="sb-fn-loc">${lineTag}</span>` : ''}` +
          `${outcomeBadge(f.outcomes[stageField])}` +
          `<span class="sb-fn-time">${formatBytes(len)}</span></span></button>`
        );
      });
      inspectBodyEl.innerHTML = `<div class="sb-fn-summary">${rows.join('')}</div>`;
      return;
    }

    const cards = [];
    for (const f of shown) {
      const stageOutcome = f.outcomes[stageField];
      const stageNs = f.durations[stageField];
      const fullKey = `${f.id}:${stageKey}`;
      const isFull = expandedFull.has(fullKey);
      const rendered = getCachedStageHtml(f, stageKey, isWasm, isFull);
      const lineTag = f.line ? `L${f.line}${f.endLine > f.line ? `–${f.endLine}` : ''}` : '';
      const truncBar = rendered.truncated
        ? `<div class="sb-trunc-bar"><span>Showing first ${formatBytes(rendered.shownChars)} of ${formatBytes(rendered.totalChars)}</span>` +
          `<button type="button" class="sb-act" data-fn-full="${escapeHtml(fullKey)}">Show full output</button></div>`
        : '';
      cards.push(
        `<div class="sb-fn-card" data-fn-line="${f.line}" data-fn-end="${f.endLine}">` +
        `<button type="button" class="sb-fn-head" data-fn-focus="${escapeHtml(f.id)}">` +
        `<span class="sb-fn-name">${escapeHtml(f.label)}</span>` +
        `<span class="sb-fn-right">${lineTag ? `<span class="sb-fn-loc">${lineTag}</span>` : ''}` +
        `${outcomeBadge(stageOutcome)}` +
        `${stageNs ? `<span class="sb-fn-time">${formatNs(stageNs)}</span>` : ''}</span>` +
        `</button>` +
        `<pre class="sb-ir-pre"><code>${rendered.html}</code></pre>` +
        truncBar +
        `</div>`,
      );
    }
    inspectBodyEl.innerHTML = `<div class="sb-fn-list">${cards.join('')}</div>`;
  }

  function renderOutputTab() {
    fnBarEl.hidden = true;
    const { result, action, target, runNote, wasmCanvasReady } = lastRun;
    const ok = result.exitCode === 0;
    const badgeCls = ok ? 'sb-badge-ok' : 'sb-badge-err';
    const label = action === 'policy'
      ? (ok ? 'Policy check passed' : `Policy check reported issues (exit ${result.exitCode})`)
      : action === 'syntax'
        ? (ok ? 'Syntax check passed' : `Syntax errors (exit ${result.exitCode})`)
        : (ok ? `Compiled cleanly (${target})` : `Build failed (exit ${result.exitCode})`);

    const sum = result.parsed?.summary;
    const cacheInfo = sum ? ` · ${sum.executed} executed, ${sum.reused} reused` : '';
    const blocks = [];
    blocks.push(
      `<div class="sb-out-head"><span class="sb-badge ${badgeCls}">${escapeHtml(label)}</span>` +
      `<span class="sb-out-time">${Math.round(result.wallMs)} ms${escapeHtml(cacheInfo)}</span></div>`,
    );
    blocks.push(`<div class="sb-out-cmd"><code>$ ${escapeHtml(result.cmdDisplay)}</code></div>`);

    if (result.parsed?.diagnostics) {
      blocks.push(`<div class="sb-out-sec"><h5>Diagnostics</h5><pre class="sb-diag-pre">${highlightDiagnostics(result.parsed.diagnostics)}</pre></div>`);
    }
    if (runNote) {
      blocks.push(`<div class="sb-out-sec"><h5>Execution</h5><pre class="sb-run-pre">${escapeHtml(runNote)}</pre></div>`);
    }
    const outActionBtns = [];
    if (wasmCanvasReady) {
      outActionBtns.push('<button type="button" class="sb-act sb-act-pri" data-sb-scroll-wasm>View live Browser Wasm Runner ↓</button>');
    }
    if (ok && result.artifactBytes?.byteLength > 0) {
      const fname = result.artifactName || 'output.bin';
      outActionBtns.push(
        `<button type="button" class="sb-act" data-sb-download-artifact>Download ${escapeHtml(fname)} (${formatBytes(result.artifactBytes.byteLength)})</button>`,
      );
    }
    if (outActionBtns.length) {
      blocks.push(`<div class="sb-out-actions">${outActionBtns.join(' ')}</div>`);
    }
    if (ok && !result.parsed?.diagnostics && !runNote) {
      const fns = result.parsed?.functions?.length || 0;
      blocks.push(
        `<div class="sb-out-ok">No diagnostics.${fns ? ` Inspect ${fns} compiled function${fns === 1 ? '' : 's'} in the <strong>L1 IR</strong>, <strong>L2 IR</strong>, <strong>ASM</strong>, and <strong>Trace</strong> tabs.` : ' Check the <strong>Trace</strong> tab for engine queries.'}</div>`,
      );
    }
    inspectBodyEl.innerHTML = `<div class="sb-out">${blocks.join('')}</div>`;
  }

  function renderTraceTab() {
    fnBarEl.hidden = true;
    const parsed = lastRun?.result?.parsed;
    const sum = parsed?.summary;
    if (!sum) {
      inspectBodyEl.innerHTML = '<div class="sb-empty"><p>No engine trace summary was captured for this run.</p></div>';
      return;
    }
    const mem = sum.memory || {};
    const stats = [
      ['Wall time', formatNs(sum.total_ns)],
      ['Executed', String(sum.executed ?? 0)],
      ['Reused (hits)', String(sum.reused ?? 0)],
      ['Cutoff', String(sum.cutoff ?? 0)],
      ['Events', String(sum.events ?? parsed.eventCount)],
      ...(mem.process_peak_bytes ? [['Peak RSS', formatBytes(mem.process_peak_bytes)]] : []),
    ];
    const statHtml = stats.map(([k, v]) => `<div class="sb-stat-card"><span>${escapeHtml(k)}</span><b>${escapeHtml(v)}</b></div>`).join('');

    const byKind = (sum.histogram?.by_kind || []).slice(0, 18);
    const kindRows = byKind.map((k) =>
      `<tr><td><code>${escapeHtml(k.kind)}</code></td><td class="num">${k.executions ?? 0}</td>` +
      `<td class="num">${k.hits ?? 0}</td><td class="num">${formatNs(k.self_ns)}</td>` +
      `<td class="num">${formatBytes(k.alloc_bytes)}</td></tr>`,
    ).join('');

    const qRows = (parsed.queryLog || []).slice(0, 80).map((q) =>
      `<tr><td><code>${escapeHtml(q.kind)}</code></td><td class="sb-q-key">${escapeHtml(q.key)}</td>` +
      `<td>${outcomeBadge(q.outcome)}</td><td class="num">${formatNs(q.ns)}</td></tr>`,
    ).join('');

    inspectBodyEl.innerHTML =
      `<div class="sb-trace">` +
      `<div class="sb-stat-grid">${statHtml}</div>` +
      (kindRows ? `<div class="sb-trace-sec"><h5>Queries by kind</h5><table class="sb-tbl"><thead><tr><th>Kind</th><th class="num">Exec</th><th class="num">Hits</th><th class="num">Self</th><th class="num">Alloc</th></tr></thead><tbody>${kindRows}</tbody></table></div>` : '') +
      (qRows ? `<div class="sb-trace-sec"><h5>Executed &amp; tracked queries (${parsed.queryLog.length})</h5><table class="sb-tbl"><thead><tr><th>Kind</th><th>Key</th><th>Outcome</th><th class="num">Time</th></tr></thead><tbody>${qRows}</tbody></table></div>` : '') +
      `</div>`;
  }

  function renderInspector() {
    if (!lastRun || (activePath && lastRun.path && lastRun.path !== activePath)) {
      fnBarEl.hidden = true;
      if (inspectBodyEl) {
        if (activeTab === 'l1' || activeTab === 'l2' || activeTab === 'asm' || activeTab === 'trace') {
          const msg = activeEntry && !isCompilableEntry(activeEntry)
            ? `Select a C++ sample file to inspect ${activeTab.toUpperCase()} output.`
            : `Compiling <code>${escapeHtml(activePath || 'sample')}</code>…`;
          inspectBodyEl.innerHTML = `<div class="sb-empty"><p>${msg}</p></div>`;
        } else {
          inspectBodyEl.innerHTML = defaultEmptyHtml;
        }
      }
      return;
    }
    if (activeTab === 'output') renderOutputTab();
    else if (activeTab === 'l1') renderFunctionsStage('l1');
    else if (activeTab === 'l2') renderFunctionsStage('l2');
    else if (activeTab === 'asm') renderFunctionsStage('asm');
    else if (activeTab === 'trace') renderTraceTab();
  }

  // ---- Running compiler / policy / project actions ----------------------------------------------

  function setBusy(on, label = '') {
    busy = on;
    for (const btn of Object.values(actBtns)) btn.disabled = on;
    if (!on) syncRunButtonWithTarget();
    if (on) setRunStatus('running', label || 'running…');
  }

  async function refreshInspectorInBackground() {
    if (!activeEntry && activePath) await selectFile(activePath);
    if (!activeEntry || !isCompilableEntry(activeEntry)) return;
    if (busy || refreshInFlight) {
      refreshQueued = true;
      return;
    }
    if (!isInspectorStale(activeTab)) return;

    const entry = activeEntry;
    const path = entry.path;
    const target = targetSel.value || defaultTargetFor(entry.try || {});
    const rev = getFileRev(path);
    const seq = ++refreshSeq;
    refreshInFlight = true;
    refreshQueued = false;
    setRunStatus('running', `refreshing (${target})…`);

    try {
      const result = await runCompilerInVm({ getVm, entry, action: 'compile', target });
      if (seq !== refreshSeq || activePath !== path) return;
      const curTarget = targetSel.value || defaultTargetFor(entry.try || {});
      if (curTarget !== target) {
        refreshQueued = true;
        return;
      }

      expandedFull.clear();
      lastRun = { path, target, rev, action: 'compile', result, runNote: '', wasmCanvasReady: false };
      populateFunctionPicker(result.parsed.functions);

      const ok = result.exitCode === 0;
      const sum = result.parsed.summary;
      const hitStr = sum?.reused ? ` · ${sum.reused} reused` : '';
      setRunStatus(ok ? 'ok' : 'err', `${ok ? 'ok' : `exit ${result.exitCode}`} · ${Math.round(result.wallMs)} ms${hitStr}`);
      if (activeTab !== 'interactive') renderInspector();
    } catch (err) {
      if (seq === refreshSeq && activePath === path) {
        setRunStatus('err', 'refresh failed');
      }
    } finally {
      refreshInFlight = false;
      if (refreshQueued && !busy) {
        refreshQueued = false;
        if (activeTab !== 'interactive' && isInspectorStale(activeTab)) {
          refreshInspectorInBackground();
        }
      }
    }
  }

  async function runAction(action) {
    if (busy) return;
    if (!activeEntry && activePath) await selectFile(activePath);
    if (!activeEntry) return;
    await flushSave(activePath, { skipRefresh: true });
    expandedFull.clear();
    refreshSeq += 1;
    refreshQueued = false;

    const meta = activeEntry.try || {};
    if (action === 'project') {
      const projDir = meta.project_dir || activePath.split('/')[0];
      const targetExe = meta.project_targets?.[0] || 'app';
      const cmd = `cd ~/samples/${shellQuote(projDir)} && ycxx build ${shellQuote(targetExe)} && ./.ycxx/out/${shellQuote(targetExe)}`;
      setRunStatus('ok', `running ${projDir} in terminal`);
      termToggleBtn?.setAttribute('aria-expanded', 'true');
      await splitTerm.runCommand(cmd);
      return;
    }

    const entry = activeEntry;
    const path = entry.path;
    const rev = getFileRev(path);
    const target = targetSel.value || defaultTargetFor(meta);
    const labelMap = {
      run: 'compiling & running…',
      compile: `compiling (${target})…`,
      syntax: 'checking syntax…',
      policy: 'checking policies…',
    };
    setBusy(true, labelMap[action] || 'running…');

    try {
      const result = await runCompilerInVm({ getVm, entry, action, target });
      let runNote = '';
      let wasmCanvasReady = false;

      if (action === 'run' && result.exitCode === 0) {
        if (target.startsWith('wasm') && result.wasmBytes) {
          const bridge = getBridge?.();
          const runSpec = meta.run || '';
          const label = path.split('/').pop().replace(/\.[^.]+$/, '.wasm');
          if (bridge && runSpec === 'browser-canvas') {
            await bridge.loadIntoRunner(label, result.wasmBytes, { openPanel: true, autoPlay: true });
            runNote = `Launched ${label} in the live Browser Wasm Runner below.\nSaved initial snapshot to ~/browser/${label.replace(/\.wasm$/, '')}-frame.ppm and ~/browser/${label.replace(/\.wasm$/, '')}-state.txt.`;
            wasmCanvasReady = true;
          } else if (bridge && runSpec.startsWith('browser-invoke')) {
            const parts = runSpec.split(/\s+/).slice(1);
            const fnName = parts[0];
            const fnArgs = parts.slice(1);
            const mod = await WebAssembly.compile(result.wasmBytes);
            const inst = await WebAssembly.instantiate(mod, {});
            if (fnName && typeof inst.exports[fnName] === 'function') {
              const t0 = performance.now();
              let val;
              try {
                val = inst.exports[fnName](...fnArgs.map(Number));
              } catch (err) {
                if (err instanceof TypeError && /BigInt/i.test(err.message)) {
                  val = inst.exports[fnName](...fnArgs.map(BigInt));
                } else {
                  throw err;
                }
              }
              const ms = (performance.now() - t0).toFixed(2);
              runNote = `Browser WebAssembly (${target}): ${fnName}(${fnArgs.join(', ')}) => ${val} (${ms} ms)\nSaved binary to ~/browser/${label}.`;
            } else {
              await bridge.loadIntoRunner(label, result.wasmBytes, { openPanel: true, autoPlay: false });
              runNote = `Loaded ${label} into the Browser Wasm Runner below.`;
              wasmCanvasReady = true;
            }
          } else if (bridge) {
            await bridge.loadIntoRunner(label, result.wasmBytes, { openPanel: true, autoPlay: true });
            runNote = `Loaded ${label} into the Browser Wasm Runner below.`;
            wasmCanvasReady = true;
          }
        } else if ((target === HOST_TARGET || target === 'aarch64-linux-ycxx' || target === 'x86_64-pc-linux-gnu' || target === 'x86_64-linux-ycxx') && result.link) {
          // Run native AArch64 or cross-compiled x86_64 (via unkernel binfmt_misc + box64) executable
          // in the embedded bottom split terminal (never touching the top terminal!).
          termToggleBtn?.setAttribute('aria-expanded', 'true');
          await splitTerm.runCommand(`${shellQuote(result.outPath)}; printf "\\n[exit %d]\\n" $?`);
          const via = (target === 'x86_64-pc-linux-gnu' || target === 'x86_64-linux-ycxx') ? ' via box64' : '';
          runNote = `Executed ${result.outPath}${via} in the Explorer Terminal below.`;
        }
      }

      lastRun = { path, target, rev, action, result, runNote, wasmCanvasReady };
      populateFunctionPicker(result.parsed.functions);

      const ok = result.exitCode === 0;
      const sum = result.parsed.summary;
      const hitStr = sum?.reused ? ` · ${sum.reused} reused` : '';
      setRunStatus(ok ? 'ok' : 'err', `${ok ? 'ok' : `exit ${result.exitCode}`} · ${Math.round(result.wallMs)} ms${hitStr}`);

      // Pick the most informative tab automatically.
      if (!ok || action === 'policy' || action === 'syntax' || action === 'run') {
        setActiveTab('output');
      } else if (activeTab === 'output' && result.parsed.functions.length) {
        setActiveTab('l1');
      } else {
        renderInspector();
      }
    } catch (err) {
      setRunStatus('err', 'error');
      setActiveTab('output');
      inspectBodyEl.innerHTML = `<div class="sb-out"><div class="sb-out-head"><span class="sb-badge sb-badge-err">VM error</span></div><pre class="sb-diag-pre">${escapeHtml(err.message || String(err))}</pre></div>`;
    } finally {
      setBusy(false);
      if (refreshQueued && activeTab !== 'interactive' && isInspectorStale(activeTab)) {
        refreshQueued = false;
        refreshInspectorInBackground();
      }
    }
  }

  function triggerPrimaryAction() {
    const actions = activeEntry?.try?.actions || [];
    if (!actions.length) return;
    let pick = actions[0];
    if (pick === 'run' && actBtns.run?.disabled) pick = 'compile';
    runAction(pick);
  }

  // ---- Event wiring -----------------------------------------------------------------------------

  function applyFilter() {
    const q = (filterEl?.value || '').trim().toLowerCase();
    const terms = q ? q.split(/\s+/) : [];
    let matched = 0;

    if (!terms.length) {
      for (const f of fileNodes) f.hidden = false;
      for (const d of dirNodes) {
        d.hidden = false;
        setDirOpen(d, savedOpen.get(d) || false, { persist: false });
      }
      if (countEl) countEl.textContent = `${totalFiles} files`;
      if (noMatchEl) noMatchEl.hidden = true;
      return;
    }

    for (const f of fileNodes) {
      const hay = f.dataset.search || '';
      const ok = terms.every((t) => hay.includes(t));
      f.hidden = !ok;
      if (ok) matched += 1;
    }

    for (let i = dirNodes.length - 1; i >= 0; i -= 1) {
      const d = dirNodes[i];
      const hasVisible = d.querySelector('.sb-file:not([hidden])') !== null;
      d.hidden = !hasVisible;
      if (hasVisible) setDirOpen(d, true, { persist: false });
    }

    if (countEl) countEl.textContent = `${matched} of ${totalFiles}`;
    if (noMatchEl) noMatchEl.hidden = matched > 0;
  }

  function visibleRows() {
    return [...treeEl.querySelectorAll('.sb-row')].filter((btn) => btn.offsetParent !== null);
  }

  treeEl.addEventListener('click', (e) => {
    const dirBtn = e.target.closest('.sb-dir-btn');
    if (dirBtn) {
      const li = dirBtn.closest('.sb-dir');
      setDirOpen(li, li.dataset.open !== 'true', { persist: !(filterEl?.value || '').trim() });
      return;
    }
    const fileBtn = e.target.closest('.sb-file-btn');
    if (fileBtn) selectFile(fileBtn.dataset.path, { updateHash: true });
  });

  treeEl.addEventListener('keydown', (e) => {
    const row = e.target.closest('.sb-row');
    if (!row) return;
    const rows = visibleRows();
    const idx = rows.indexOf(row);
    if (idx < 0) return;

    if (e.key === 'ArrowDown') { e.preventDefault(); rows[Math.min(rows.length - 1, idx + 1)]?.focus(); }
    else if (e.key === 'ArrowUp') { e.preventDefault(); rows[Math.max(0, idx - 1)]?.focus(); }
    else if (e.key === 'Home') { e.preventDefault(); rows[0]?.focus(); }
    else if (e.key === 'End') { e.preventDefault(); rows[rows.length - 1]?.focus(); }
    else if (e.key === 'ArrowRight') {
      const dirLi = row.closest('.sb-dir');
      if (row.classList.contains('sb-dir-btn') && dirLi) {
        e.preventDefault();
        if (dirLi.dataset.open !== 'true') setDirOpen(dirLi, true);
        else rows[idx + 1]?.focus();
      }
    } else if (e.key === 'ArrowLeft') {
      const dirLi = row.closest('.sb-dir');
      if (row.classList.contains('sb-dir-btn') && dirLi && dirLi.dataset.open === 'true') {
        e.preventDefault();
        setDirOpen(dirLi, false);
      } else {
        const parentDir = row.closest('.sb-branch')?.closest('.sb-dir');
        if (parentDir) { e.preventDefault(); parentDir.querySelector(':scope > .sb-dir-btn')?.focus(); }
      }
    }
  });

  bcEl?.addEventListener('click', (e) => {
    const btn = e.target.closest('[data-bc-dir]');
    if (!btn) return;
    root.dataset.sidebar = 'open';
    filesToggleBtn?.setAttribute('aria-expanded', 'true');
    const dirLi = dirNodes.find((d) => d.dataset.dir === btn.dataset.bcDir);
    if (!dirLi) return;
    expandAncestors(`${btn.dataset.bcDir}/_`);
    setDirOpen(dirLi, true);
    dirLi.querySelector(':scope > .sb-dir-btn')?.focus();
  });

  filterEl?.addEventListener('input', applyFilter);
  filterEl?.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && filterEl.value) { e.preventDefault(); filterEl.value = ''; applyFilter(); }
    else if (e.key === 'ArrowDown') { e.preventDefault(); visibleRows()[0]?.focus(); }
  });

  filesToggleBtn?.addEventListener('click', () => {
    sidebarAutoCollapsed = false;
    if (root.dataset.interactiveWide === 'true') {
      root.dataset.interactiveWide = 'false';
      if (itraceWideBtn) {
        itraceWideBtn.setAttribute('aria-pressed', 'false');
        itraceWideBtn.textContent = 'Wide';
      }
      root.dataset.sidebar = 'open';
      filesToggleBtn.setAttribute('aria-expanded', 'true');
      interactiveTrace.scheduleFit(true);
      return;
    }
    const open = root.dataset.sidebar !== 'open';
    root.dataset.sidebar = open ? 'open' : 'closed';
    filesToggleBtn.setAttribute('aria-expanded', String(open));
    if (activeTab === 'interactive') interactiveTrace.scheduleFit(true);
  });

  for (const btn of keymapBtns) {
    btn.addEventListener('click', () => {
      const next = btn.dataset.sbKeymap;
      if (next === keymapMode) return;
      keymapMode = next;
      updateKeymapUi();
      try { localStorage.setItem('ycxx-samples-keymap', keymapMode); } catch { /* optional */ }
      if (cmView && keymapComp) {
        cmView.dispatch({ effects: keymapComp.reconfigure(keymapExtFor(keymapMode)) });
        cmView.focus();
      }
    });
  }

  resetBtn?.addEventListener('click', async () => {
    if (!activeEntry) return;
    buffers.set(activePath, activeEntry.raw);
    dirtyPaths.delete(activePath);
    unsavedPaths.delete(activePath);
    updateDirtyIndicators();
    syncSaveButton();
    if (cmView) setEditorContent(activeEntry.raw, activeEntry.ext);
    await flushSave(activePath);
    setSaveState('synced', 'reset & synced');
  });

  autoSaveChk?.addEventListener('change', () => {
    autoSave = Boolean(autoSaveChk.checked);
    try { localStorage.setItem('ycxx-samples-autosave', String(autoSave)); } catch { /* optional */ }
    if (autoSave) {
      if (unsavedPaths.has(activePath)) flushSave(activePath);
    } else {
      if (saveTimer) {
        clearTimeout(saveTimer);
        saveTimer = null;
      }
      if (unsavedPaths.has(activePath)) setSaveState('pending', 'unsaved (⌘S / :w)');
      syncSaveButton();
    }
  });
  saveBtn?.addEventListener('click', () => { flushSave(activePath); });

  copyBtn?.addEventListener('click', async () => {
    try { await navigator.clipboard.writeText(currentSource()); } catch { return; }
    copyBtn.classList.add('done');
    const label = copyBtn.querySelector('span');
    if (label) label.textContent = 'Copied';
    setTimeout(() => {
      copyBtn.classList.remove('done');
      if (label) label.textContent = 'Copy';
    }, 1400);
  });

  termToggleBtn?.addEventListener('click', () => {
    splitTerm.toggle();
    termToggleBtn.setAttribute('aria-expanded', String(splitTerm.isOpen()));
  });
  root.querySelector('[data-sb-term-clear]')?.addEventListener('click', () => splitTerm.clear());
  root.querySelector('[data-sb-term-hide]')?.addEventListener('click', () => {
    splitTerm.hide();
    termToggleBtn?.setAttribute('aria-expanded', 'false');
  });

  // Side-by-side vs Stacked (top/bottom) workspace layout
  function setLayoutMode(stacked) {
    root.dataset.layout = stacked ? 'stacked' : 'side';
    if (layoutBtn) {
      layoutBtn.setAttribute('aria-pressed', String(stacked));
      const lbl = layoutBtn.querySelector('span');
      if (lbl) lbl.textContent = stacked ? 'Side' : 'Stack';
    }
    if (splitterEl) splitterEl.setAttribute('aria-orientation', stacked ? 'horizontal' : 'vertical');
    if (activeTab === 'interactive') interactiveTrace.scheduleFit(true);
  }
  try {
    if (localStorage.getItem('ycxx-samples-layout') === 'stacked') setLayoutMode(true);
  } catch { /* optional */ }
  layoutBtn?.addEventListener('click', () => {
    const stacked = root.dataset.layout !== 'stacked';
    setLayoutMode(stacked);
    try { localStorage.setItem('ycxx-samples-layout', stacked ? 'stacked' : 'side'); } catch { /* optional */ }
  });

  // Explorer fullscreen toggle (native Fullscreen API with CSS overlay fallback)
  function syncFullscreenUi() {
    const on = isFullscreen();
    if (fullscreenBtn) {
      fullscreenBtn.setAttribute('aria-pressed', String(on));
      const lbl = fullscreenBtn.querySelector('span');
      if (lbl) lbl.textContent = on ? 'Exit' : 'Full';
    }
    placeFullBleed();
    if (activeTab === 'interactive') interactiveTrace.scheduleFit(true);
    if (splitTerm.isOpen()) splitTerm._scheduleFit(true);
  }
  fullscreenBtn?.addEventListener('click', async () => {
    if (document.fullscreenElement === root) {
      try { await document.exitFullscreen(); } catch { /* ignore */ }
      syncFullscreenUi();
      return;
    }
    if (root.classList.contains('sb-fs')) {
      root.classList.remove('sb-fs');
      syncFullscreenUi();
      return;
    }
    if (typeof root.requestFullscreen === 'function') {
      try {
        await root.requestFullscreen();
        syncFullscreenUi();
        return;
      } catch { /* fall back to CSS fullscreen */ }
    }
    root.classList.add('sb-fs');
    syncFullscreenUi();
  });
  document.addEventListener('fullscreenchange', syncFullscreenUi);
  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && root.classList.contains('sb-fs') &&
        !e.target?.closest?.('.cm-editor, .sb-itrace-body, .sb-term-body')) {
      root.classList.remove('sb-fs');
      syncFullscreenUi();
    }
  });

  // Draggable splitter between CodeMirror editor and Compiler Inspector
  let splitRatioX = null;
  let splitRatioY = null;
  function applySplitRatio(axis, ratio) {
    const clamped = Math.max(0.2, Math.min(0.8, ratio));
    if (axis === 'y') {
      splitRatioY = clamped;
      root.style.setProperty('--sb-top-fr', `${(clamped * 2).toFixed(4)}fr`);
      root.style.setProperty('--sb-bot-fr', `${((1 - clamped) * 2).toFixed(4)}fr`);
    } else {
      splitRatioX = clamped;
      root.style.setProperty('--sb-left-fr', `${(clamped * 2).toFixed(4)}fr`);
      root.style.setProperty('--sb-right-fr', `${((1 - clamped) * 2).toFixed(4)}fr`);
    }
    if (activeTab === 'interactive') interactiveTrace.scheduleFit(true);
  }
  function resetSplitRatio() {
    if (root.dataset.layout === 'stacked') {
      splitRatioY = null;
      root.style.removeProperty('--sb-top-fr');
      root.style.removeProperty('--sb-bot-fr');
    } else {
      splitRatioX = null;
      root.style.removeProperty('--sb-left-fr');
      root.style.removeProperty('--sb-right-fr');
    }
    if (activeTab === 'interactive') interactiveTrace.scheduleFit(true);
  }
  splitterEl?.addEventListener('dblclick', resetSplitRatio);
  splitterEl?.addEventListener('keydown', (e) => {
    const stacked = root.dataset.layout === 'stacked';
    const step = 0.04;
    if (!stacked && (e.key === 'ArrowLeft' || e.key === 'ArrowRight')) {
      e.preventDefault();
      const cur = splitRatioX ?? (activeTab === 'interactive' ? 0.38 : 0.51);
      applySplitRatio('x', cur + (e.key === 'ArrowRight' ? step : -step));
    } else if (stacked && (e.key === 'ArrowUp' || e.key === 'ArrowDown')) {
      e.preventDefault();
      const cur = splitRatioY ?? 0.41;
      applySplitRatio('y', cur + (e.key === 'ArrowDown' ? step : -step));
    } else if (e.key === 'Home') {
      e.preventDefault();
      resetSplitRatio();
    }
  });
  splitterEl?.addEventListener('pointerdown', (e) => {
    if (e.button !== 0 || !workEl) return;
    e.preventDefault();
    const stacked = root.dataset.layout === 'stacked';
    const sideEl = root.querySelector('.sb-side');
    const sideW = (!stacked && sideEl && root.dataset.sidebar !== 'closed') ? sideEl.getBoundingClientRect().width : 0;
    const rect = workEl.getBoundingClientRect();
    const startEdge = stacked ? rect.top : rect.left + sideW;
    const avail = Math.max(100, (stacked ? rect.height : rect.width - sideW) - 6);
    root.classList.add('sb-resizing');
    try { splitterEl.setPointerCapture(e.pointerId); } catch { /* ignore */ }
    const onMove = (ev) => {
      const pos = stacked ? ev.clientY : ev.clientX;
      applySplitRatio(stacked ? 'y' : 'x', (pos - startEdge) / avail);
    };
    const onUp = () => {
      root.classList.remove('sb-resizing');
      splitterEl.removeEventListener('pointermove', onMove);
      splitterEl.removeEventListener('pointerup', onUp);
      splitterEl.removeEventListener('pointercancel', onUp);
    };
    splitterEl.addEventListener('pointermove', onMove);
    splitterEl.addEventListener('pointerup', onUp);
    splitterEl.addEventListener('pointercancel', onUp);
  });

  itraceWatchChk?.addEventListener('change', () => {
    if (activeTab === 'interactive') launchInteractiveTrace({ force: true });
  });
  itraceRestartBtn?.addEventListener('click', () => launchInteractiveTrace({ force: true }));
  itraceStopBtn?.addEventListener('click', () => interactiveTrace.stop());
  for (const btn of itraceFontBtns) {
    btn.addEventListener('click', () => {
      interactiveTrace.setFontSize(interactiveTrace.fontSize + Number(btn.dataset.sbItraceFont || 0));
    });
  }
  itraceWideBtn?.addEventListener('click', () => {
    const wide = root.dataset.interactiveWide !== 'true';
    root.dataset.interactiveWide = wide ? 'true' : 'false';
    itraceWideBtn.setAttribute('aria-pressed', String(wide));
    itraceWideBtn.textContent = wide ? 'Split' : 'Wide';
    interactiveTrace.scheduleFit(true);
  });

  targetSel?.addEventListener('change', () => {
    syncRunButtonWithTarget();
    if (activeTab === 'interactive') {
      launchInteractiveTrace({ force: false });
    } else if (activeTab === 'l1' || activeTab === 'l2' || activeTab === 'asm' || activeTab === 'trace') {
      refreshInspectorInBackground();
    }
  });
  for (const [name, btn] of Object.entries(actBtns)) {
    btn.addEventListener('click', () => runAction(name));
  }
  for (const b of tabBtns) {
    b.addEventListener('click', () => setActiveTab(b.dataset.sbTab));
  }

  fnSelEl?.addEventListener('change', () => {
    selectedFnId = fnSelEl.value;
    const fn = selectedFnId === '__all__' ? null : lastRun?.result?.parsed?.functions?.find((f) => f.id === selectedFnId);
    selectedFnName = fn?.name || null;
    renderInspector();
    if (fn?.line) highlightEditorLines(fn.line, fn.endLine);
    else highlightEditorLines(0, 0);
  });

  inspectBodyEl?.addEventListener('click', (e) => {
    if (e.target.closest('[data-sb-scroll-wasm]')) {
      document.getElementById('pg-bridge')?.scrollIntoView({ behavior: 'smooth', block: 'center' });
      return;
    }
    if (e.target.closest('[data-sb-download-artifact]')) {
      const bytes = lastRun?.result?.artifactBytes;
      if (bytes?.byteLength) {
        const name = lastRun.result.artifactName || 'output.bin';
        const blob = new Blob([bytes], { type: 'application/octet-stream' });
        const url = URL.createObjectURL(blob);
        const a = document.createElement('a');
        a.href = url;
        a.download = name;
        document.body.append(a);
        a.click();
        a.remove();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
      }
      return;
    }
    const pick = e.target.closest('[data-fn-select]');
    if (pick) {
      selectedFnId = pick.dataset.fnSelect;
      fnSelEl.value = selectedFnId;
      const fn = lastRun?.result?.parsed?.functions?.find((f) => f.id === selectedFnId);
      selectedFnName = fn?.name || null;
      renderInspector();
      if (fn?.line) highlightEditorLines(fn.line, fn.endLine);
      return;
    }
    const fullBtn = e.target.closest('[data-fn-full]');
    if (fullBtn) {
      expandedFull.add(fullBtn.dataset.fnFull);
      renderInspector();
      return;
    }
    const annLine = e.target.closest('.sb-ann-line[data-src-line]');
    if (annLine) {
      const line = Number(annLine.dataset.srcLine || 0);
      const endLine = Number(annLine.dataset.srcEnd || line);
      const card = annLine.closest('.sb-fn-card');
      if (card) {
        for (const el of card.querySelectorAll('.sb-ann-line.on')) el.classList.remove('on');
        for (const el of card.querySelectorAll(`.sb-ann-line[data-src-line="${line}"]`)) el.classList.add('on');
      }
      if (line) highlightEditorLines(line, endLine);
      return;
    }
    const head = e.target.closest('[data-fn-focus]');
    if (head) {
      const card = head.closest('.sb-fn-card');
      const line = Number(card?.dataset.fnLine || 0);
      const endLine = Number(card?.dataset.fnEnd || line);
      if (line) highlightEditorLines(line, endLine);
    }
  });

  inspectBodyEl.addEventListener('mouseover', (e) => {
    const annLine = e.target.closest('.sb-ann-line[data-src-line]');
    if (!annLine) return;
    const card = annLine.closest('.sb-fn-card');
    if (!card) return;
    const line = annLine.dataset.srcLine;
    for (const el of card.querySelectorAll('.sb-ann-line.hover')) el.classList.remove('hover');
    for (const el of card.querySelectorAll(`.sb-ann-line[data-src-line="${line}"]`)) el.classList.add('hover');
  });
  inspectBodyEl.addEventListener('mouseout', (e) => {
    const annLine = e.target.closest('.sb-ann-line[data-src-line]');
    if (!annLine) return;
    const card = annLine.closest('.sb-fn-card');
    if (!card) return;
    for (const el of card.querySelectorAll('.sb-ann-line.hover')) el.classList.remove('hover');
  });

  function applyHash() {
    if (!location.hash.startsWith('#sample=')) return false;
    const target = decodeURIComponent(location.hash.slice('#sample='.length));
    if (!fileNodes.some((li) => li.dataset.file === target)) return false;
    selectFile(target, { scrollTree: true });
    document.getElementById('samples')?.scrollIntoView({ block: 'start' });
    return true;
  }

  let hydrated = false;
  function hydrateOnce() {
    if (hydrated || !activePath) return;
    hydrated = true;
    selectFile(activePath);
  }

  window.addEventListener('hashchange', applyHash);
  if (applyHash()) {
    hydrated = true;
  } else if (activePath) {
    // Now that the explorer sits above the fold, defer importing the CodeMirror bundle until first
    // interaction or an idle tick so initial paint and VM boot start without contention.
    root.addEventListener('pointerdown', hydrateOnce, { once: true, capture: true });
    root.addEventListener('focusin', hydrateOnce, { once: true, capture: true });
    if (typeof requestIdleCallback === 'function') {
      requestIdleCallback(() => hydrateOnce(), { timeout: 1200 });
    } else {
      setTimeout(hydrateOnce, 450);
    }
  }

  return { selectFile, runAction, splitTerm, interactiveTrace, viewportWin };
}
