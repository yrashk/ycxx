// ycxx.org/try (#3669): interactive syntax-highlighted browser for ~/samples.
//
// The initial tree and first file are server-rendered by tools/site/sitegen/playground.py; this
// module fetches the pre-highlighted samples-<hash>.json manifest once and handles folder
// expand/collapse, instant filtering, keyboard navigation, copy, edit-in-VM, and #sample= links.

function formatBytes(n) {
  if (n < 1024) return `${n} B`;
  if (n < 1048576) return `${(n / 1024).toFixed(1)} KiB`;
  return `${(n / 1048576).toFixed(1)} MiB`;
}

function escapeHtml(s) {
  return String(s)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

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

function renderCodeLines(htmlLines) {
  const out = new Array(htmlLines.length);
  for (let i = 0; i < htmlLines.length; i += 1) {
    out[i] = `<div class="sb-line"><span class="sb-ln" aria-hidden="true">${i + 1}</span><span class="sb-lc">${htmlLines[i]}</span></div>`;
  }
  return out.join('');
}

function shellQuote(s) {
  return /^[A-Za-z0-9_./-]+$/.test(s) ? s : `'${s.replace(/'/g, "'\\''")}'`;
}

export function initSamplesBrowser(root, { onEdit } = {}) {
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
  const codeWrapEl = root.querySelector('.sb-code-wrap');
  const codeEl = root.querySelector('.sb-code code');
  const copyBtn = root.querySelector('[data-sb-copy]');
  const editBtn = root.querySelector('[data-sb-edit]');
  const ghLink = root.querySelector('[data-sb-gh]');

  const fileNodes = [...treeEl.querySelectorAll('.sb-file')];
  const dirNodes = [...treeEl.querySelectorAll('.sb-dir')];
  const totalFiles = fileNodes.length;
  const savedOpen = new WeakMap();
  for (const d of dirNodes) savedOpen.set(d, d.dataset.open === 'true');

  let activePath = root.dataset.active || '';
  let manifestPromise = null;

  function loadManifest() {
    if (!manifestPromise) {
      manifestPromise = fetch(new URL(url, location.href).href)
        .then((r) => {
          if (!r.ok) throw new Error(`HTTP ${r.status}`);
          return r.json();
        })
        .catch((err) => {
          manifestPromise = null;
          throw err;
        });
    }
    return manifestPromise;
  }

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

  async function selectFile(filePath, { scrollTree = false, updateHash = false } = {}) {
    if (!filePath) return false;
    expandAncestors(filePath);
    markActive(filePath);
    if (scrollTree) {
      const activeBtn = treeEl.querySelector('.sb-file-btn.on');
      activeBtn?.scrollIntoView({ block: 'nearest' });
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
    // Guard against a newer selection winning while fetch was in flight.
    if (activePath !== filePath) return true;

    bcEl.innerHTML = renderBreadcrumb(entry.path);
    descEl.innerHTML = entry.shows_html;
    statsEl.textContent = `${entry.lang} · ${entry.lines} ${entry.lines === 1 ? 'line' : 'lines'} · ${formatBytes(entry.bytes)}`;
    codeEl.innerHTML = renderCodeLines(entry.html);
    codeWrapEl.scrollTop = 0;
    codeWrapEl.scrollLeft = 0;
    if (ghLink && repoUrl) ghLink.href = `${repoUrl}/${entry.path}`;
    if (updateHash && location.hash.startsWith('#sample=')) {
      history.replaceState(null, '', `#sample=${encodeURIComponent(entry.path)}`);
    }
    return true;
  }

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

    // Bottom-up so nested directories reflect whether any descendant matched.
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
    if (fileBtn) {
      selectFile(fileBtn.dataset.path, { updateHash: true });
    }
  });

  treeEl.addEventListener('keydown', (e) => {
    const row = e.target.closest('.sb-row');
    if (!row) return;
    const rows = visibleRows();
    const idx = rows.indexOf(row);
    if (idx < 0) return;

    if (e.key === 'ArrowDown') {
      e.preventDefault();
      rows[Math.min(rows.length - 1, idx + 1)]?.focus();
    } else if (e.key === 'ArrowUp') {
      e.preventDefault();
      rows[Math.max(0, idx - 1)]?.focus();
    } else if (e.key === 'Home') {
      e.preventDefault();
      rows[0]?.focus();
    } else if (e.key === 'End') {
      e.preventDefault();
      rows[rows.length - 1]?.focus();
    } else if (e.key === 'ArrowRight') {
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
        if (parentDir) {
          e.preventDefault();
          parentDir.querySelector(':scope > .sb-dir-btn')?.focus();
        }
      }
    }
  });

  bcEl?.addEventListener('click', (e) => {
    const btn = e.target.closest('[data-bc-dir]');
    if (!btn) return;
    const dirLi = dirNodes.find((d) => d.dataset.dir === btn.dataset.bcDir);
    if (!dirLi) return;
    expandAncestors(`${btn.dataset.bcDir}/_`);
    setDirOpen(dirLi, true);
    dirLi.querySelector(':scope > .sb-dir-btn')?.focus();
  });

  filterEl?.addEventListener('input', applyFilter);
  filterEl?.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && filterEl.value) {
      e.preventDefault();
      filterEl.value = '';
      applyFilter();
    } else if (e.key === 'ArrowDown') {
      e.preventDefault();
      visibleRows()[0]?.focus();
    }
  });

  copyBtn?.addEventListener('click', async () => {
    const raw = [...codeEl.querySelectorAll('.sb-lc')].map((el) => el.textContent).join('\n') + '\n';
    try {
      await navigator.clipboard.writeText(raw);
    } catch {
      return;
    }
    copyBtn.classList.add('done');
    const label = copyBtn.querySelector('span');
    if (label) label.textContent = 'Copied';
    setTimeout(() => {
      copyBtn.classList.remove('done');
      if (label) label.textContent = 'Copy';
    }, 1400);
  });

  editBtn?.addEventListener('click', () => {
    if (!activePath || !onEdit) return;
    onEdit(`vim ~/samples/${shellQuote(activePath)}`);
  });

  function applyHash() {
    if (!location.hash.startsWith('#sample=')) return;
    const target = decodeURIComponent(location.hash.slice('#sample='.length));
    if (!fileNodes.some((li) => li.dataset.file === target)) return;
    selectFile(target, { scrollTree: true });
    document.getElementById('samples')?.scrollIntoView({ block: 'start' });
  }

  window.addEventListener('hashchange', applyHash);
  applyHash();

  // Warm the manifest in the background once idle so clicking any sample is instant.
  if (url) {
    const prefetch = () => { loadManifest().catch(() => {}); };
    if (typeof requestIdleCallback === 'function') requestIdleCallback(prefetch, { timeout: 2500 });
    else setTimeout(prefetch, 600);
  }

  return { selectFile };
}
