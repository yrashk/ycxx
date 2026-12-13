// The issue and PR graph (ycxx.org/issues/): every issue (circle) and pull request (square)
// from data/issues.json, laid out by d3-force (assets/vendor, ISC) and drawn on a canvas.
// Drag to pan, wheel or pinch to zoom, hover for the title, click to pin an item and its
// neighbours, double-click to open it on GitHub. #123 in the URL pins issue 123.
(() => {
  const wrap = document.getElementById('gwrap');
  if (!wrap) return;
  const cv = document.getElementById('gcv'), ctx = cv.getContext('2d');
  const tip = document.getElementById('gtip'), hint = document.getElementById('ghint');
  const $ = id => document.getElementById(id);
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
  const FAM = {
    front: ['pp', 'lex', 'parse', 'items', 'ast'],
    sema: ['sema-decl', 'sema-expr', 'sema-lookup', 'sema-overload', 'sema-templates', 'consteval'],
    back: ['ir', 'interp', 'opt', 'solver', 'codegen-aarch64', 'codegen-x86-64'],
    obj: ['obj-elf', 'obj-macho', 'link', 'abi', 'debuginfo'],
    engine: ['query-engine', 'daemon', 'lsp', 'driver', 'modules'],
    proc: ['tests', 'infra', 'bench', 'spec', 'provenance', 'diagnostics'],
  };
  const FAMN = { front: 'Front end', sema: 'Semantics & consteval', back: 'IR & code generation', obj: 'Objects, ABI & link',
    engine: 'Engine, driver & LSP', proc: 'Tests, infra & process', none: 'No area' };
  const FAMC = ['#3b82f6', '#e0457b', '#f59e0b', '#10b981', '#8b5cf6', '#06b6d4'];
  const famOf = n => { for (const [k, v] of Object.entries(FAM)) if (n.areas.some(a => v.includes(a))) return k; return 'none'; };
  const css = k => getComputedStyle(wrap).getPropertyValue(k).trim();
  function ramp(t) { // a dark-to-light blue-green-yellow ramp for ordered values (milestones, dates)
    const stops = [[68, 1, 84], [59, 82, 139], [33, 145, 140], [94, 201, 98], [253, 231, 37]];
    const x = Math.max(0, Math.min(1, t)) * (stops.length - 1), i = Math.min(stops.length - 2, Math.floor(x)), f = x - i;
    const c = stops[i].map((v, k) => Math.round(v + (stops[i + 1][k] - v) * f));
    return `rgb(${c})`;
  }

  fetch(wrap.dataset.src).then(r => { if (!r.ok) throw new Error(r.status); return r.json(); }).then(start).catch(e => {
    hint.textContent = 'the graph data did not load (' + e.message + ')';
  });

  function start(G) {
    const nodes = G.nodes.map(n => ({ ...n, fam: famOf(n), deg: 0 }));
    const byN = new Map(nodes.map(n => [n.n, n]));
    const links = G.edges.map(([a, b, k]) => ({ source: byN.get(a), target: byN.get(b), k })).filter(l => l.source && l.target);
    links.forEach(l => { l.source.deg++; l.target.deg++; });
    const nb = new Map(nodes.map(n => [n, new Set()]));
    links.forEach(l => { nb.get(l.source).add(l.target); nb.get(l.target).add(l.source); });
    // Each item's links by direction and kind, for the pinned panel: [kind, outgoing?, label].
    const REL = [['closes', true, 'Closes'], ['closes', false, 'Closed by'], ['sub', true, 'Sub-issues'], ['sub', false, 'Parent'],
      ['mention', true, 'Mentions'], ['mention', false, 'Mentioned by']];
    const rel = new Map(nodes.map(n => [n, REL.map(() => [])]));
    links.forEach(l => REL.forEach(([kind, out], i) => {
      if (l.k !== kind) return;
      rel.get(out ? l.source : l.target)[i].push(out ? l.target : l.source);
    }));
    const url = n => `https://github.com/yrashk/ycxx/${n.pr ? 'pull' : 'issues'}/${n.n}`;
    const areas = [...new Set(nodes.flatMap(n => n.areas))].sort();
    $('ga').insertAdjacentHTML('beforeend', areas.map(a => `<option>${esc(a)}</option>`).join(''));
    const ms = [...new Set(nodes.map(n => n.milestone))].sort();
    const days = nodes.map(n => Date.parse(n.created)).filter(x => x), d0 = Math.min(...days), d1 = Math.max(...days);

    let W = 0, H = 0, dpr = 1, k = 0.7, tx = 0, ty = 0, hover = null, pin = null, pal = {}, vis = new Set();
    const linkOn = l => $('l-' + l.k).checked;
    function base(n) {
      if (n.pr) { if (!$('g-pr').checked) return false; }
      else if (n.status === 'closed' ? !$('g-closed').checked : !$('g-open').checked) return false;
      const a = $('ga').value; return !(a && !n.areas.includes(a));
    }
    function refilter() {
      const b = new Set(nodes.filter(base));
      if ($('g-iso').checked) { vis = b; return; }
      vis = new Set();
      for (const l of links) if (linkOn(l) && b.has(l.source) && b.has(l.target)) { vis.add(l.source); vis.add(l.target); }
    }
    const key = n => ({ status: n.status, area: n.fam, kind: n.kind, ms: n.milestone, age: n.created.slice(0, 7) })[pal.mode];
    function palette() {
      const p = { fg: css('--fg'), muted: css('--faint'), rule: css('--rule'), acc: css('--accent'), done: css('--done'),
        part: css('--partial'), miss: css('--missing'), mono: css('--mono') };
      const mode = $('gc').value; const map = {}, names = {};
      if (mode === 'status') {
        Object.assign(map, { open: p.done, claimed: p.part, 'needs-decision': p.acc, blocked: p.miss, 'pr-open': '#10b981', merged: '#8b5cf6', closed: p.muted });
        Object.assign(names, { open: 'open issue', claimed: 'status:claimed', 'needs-decision': 'status:needs-decision', blocked: 'status:blocked', 'pr-open': 'open PR', merged: 'merged PR', closed: 'closed' });
      } else if (mode === 'area') {
        Object.keys(FAM).forEach((f, i) => { map[f] = FAMC[i]; names[f] = FAMN[f]; }); map.none = p.muted; names.none = FAMN.none;
      } else if (mode === 'kind') {
        Object.assign(map, { bug: p.miss, task: p.done, epic: p.acc, design: p.part, '': p.muted });
        Object.assign(names, { bug: 'kind:bug', task: 'kind:task', epic: 'kind:epic', design: 'kind:design', '': 'no kind' });
      } else if (mode === 'ms') {
        ms.forEach((m, i) => { map[m] = m ? ramp(i / Math.max(1, ms.length - 1)) : p.muted; names[m] = m || 'no milestone'; });
      } else {
        const months = [...new Set(nodes.map(n => n.created.slice(0, 7)))].sort();
        months.forEach(m => { map[m] = ramp((Date.parse(m + '-15') - d0) / Math.max(1, d1 - d0)); names[m] = m; });
      }
      return { ...p, map, names, mode };
    }
    function legend() {
      const c = {}; for (const n of vis) { const x = key(n); c[x] = (c[x] || 0) + 1; }
      $('glegend').innerHTML = Object.keys(pal.map).filter(x => c[x]).map(x =>
        `<div><i style="background:${pal.map[x]}"></i>${esc(pal.names[x])}<em>${c[x]}</em></div>`).join('');
      $('gcount').textContent = `${vis.size} shown of ${nodes.length}`;
    }
    // A node's radius. By content: a PR by the lines it changes, an issue by the characters of its
    // description and comments, on a square-root scale so that area follows size. By links: its degree.
    const lines = n => n.lines ? n.lines[0] + n.lines[1] : null;
    const bySize = n => {
      const l = lines(n);
      const v = n.pr && l != null ? 2 + 0.5 * Math.sqrt(l / 10) : 2 + 0.55 * Math.sqrt((n.text || 0) / 100);
      return Math.min(16, Math.max(2.2, v));
    };
    const byLinks = n => 2.2 + Math.sqrt(n.deg) * 1.1 + (n.kind === 'epic' ? 2.5 : 0);
    let sizing = $('gs') ? $('gs').value : 'content';
    const r = n => (sizing === 'links' ? byLinks(n) : bySize(n));
    const human = v => v >= 1e6 ? (v / 1e6).toFixed(1) + 'M' : v >= 1e4 ? Math.round(v / 1e3) + 'k' : v >= 1e3 ? (v / 1e3).toFixed(1) + 'k' : String(v);
    const shortSize = n => {
      const l = lines(n);
      if (n.pr) return l != null ? `<span title="lines added and deleted"><b>+${human(n.lines[0])}</b> <s>−${human(n.lines[1])}</s></span>` : '';
      return n.text ? `<span title="characters in the description and comments">${human(n.text)}</span>` : '';
    };
    const sizeText = n => {
      const l = lines(n);
      return n.pr && l != null ? `+${human(n.lines[0])} −${human(n.lines[1])} lines, ${n.files} file${n.files === 1 ? '' : 's'}`
                               : `${human(n.text || 0)} characters of text`;
    };
    const forceLinks = links.filter(l => l.k !== 'mention' || (l.source.deg < 60 && l.target.deg < 60));
    const sim = d3.forceSimulation(nodes)
      .force('link', d3.forceLink(forceLinks).distance(l => l.k === 'mention' ? 34 : 20).strength(l => l.k === 'mention' ? 0.2 : 0.6))
      .force('charge', d3.forceManyBody().strength(-14).distanceMax(260))
      .force('x', d3.forceX().strength(0.045)).force('y', d3.forceY().strength(0.045))
      .force('collide', d3.forceCollide(n => r(n) + 0.8)).alphaDecay(0.028)
      .on('tick', draw).on('end', () => { hint.textContent = 'drag to pan · wheel to zoom · click to pin'; });

    function resize() {
      const b = wrap.getBoundingClientRect(); dpr = devicePixelRatio || 1; W = b.width; H = b.height;
      cv.width = Math.round(W * dpr); cv.height = Math.round(H * dpr); draw();
    }
    const q = () => $('gq').value.trim().replace(/^#/, '').toLowerCase();
    const list = $('issue-list');
    const matches = (node, term) => String(node.n) === term || node.title.toLowerCase().includes(term);
    const recent = [...nodes].sort((a,b) => b.n - a.n);
    function results() {
      const term = q();
      const found = recent.filter(node => vis.has(node) && matches(node,term));
      $('matches').textContent = found.length.toLocaleString() + ' items';
      if (list.hidden) return;
      list.replaceChildren();
      if (!found.length) list.textContent = 'No matches. Try another search or change the filters.';
      let start = 0;
      function more() {
        for (const n of found.slice(start,start+50)) {
          const row = document.createElement('a');
          row.href = 'https://github.com/yrashk/ycxx/' + (n.pr ? 'pull/' : 'issues/') + n.n;
          row.innerHTML = '<span>#' + n.n + '</span><strong>' + esc(n.title) + '</strong><small>' +
            (n.pr ? 'PR' : 'Issue') + ' · ' + esc(n.status) + '</small>';
          list.append(row);
        }
        start += 50;
        if (start < found.length) {
          const button = document.createElement('button');
          button.textContent = 'Show more';
          button.onclick = () => { button.remove(); more(); };
          list.append(button);
        }
      }
      more();
      list.scrollTop = 0;
    }
    for (const id of ['network','rows']) $(id).onclick = () => {
      list.hidden = id === 'network';
      $('network').setAttribute('aria-pressed', String(list.hidden));
      $('rows').setAttribute('aria-pressed', String(!list.hidden));
      results();
      draw();
    };
    $('gq').addEventListener('input', results);
    wrap.closest('.ig').addEventListener('change', results);
    function draw() {
      if (!W || !list.hidden) return;
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0); ctx.clearRect(0, 0, W, H);
      ctx.save(); ctx.translate(W / 2 + tx, H / 2 + ty); ctx.scale(k, k);
      const focus = pin || hover, fset = focus ? nb.get(focus) : null;
      for (const l of links) {
        if (!linkOn(l) || !vis.has(l.source) || !vis.has(l.target)) continue;
        const hi = focus && (l.source === focus || l.target === focus);
        ctx.strokeStyle = hi ? pal.fg : (l.k === 'mention' ? pal.rule : pal.muted);
        ctx.globalAlpha = hi ? 0.9 : focus ? 0.15 : (l.k === 'mention' ? 0.6 : 0.85);
        ctx.lineWidth = (hi ? 1.6 : l.k === 'mention' ? 0.5 : 1.3) / k;
        ctx.setLineDash(l.k === 'sub' ? [4 / k, 3 / k] : []);
        ctx.beginPath(); ctx.moveTo(l.source.x, l.source.y); ctx.lineTo(l.target.x, l.target.y); ctx.stroke();
      }
      ctx.setLineDash([]);
      const s = q();
      for (const n of nodes) {
        if (!vis.has(n)) continue;
        const dim = (focus && n !== focus && !fset.has(n)) || (s && !matches(n,s));
        ctx.globalAlpha = dim ? 0.13 : 1; ctx.fillStyle = pal.map[key(n)] || pal.muted;
        ctx.beginPath();
        if (n.pr) { const z = r(n) * 0.9; ctx.rect(n.x - z, n.y - z, 2 * z, 2 * z); } else ctx.arc(n.x, n.y, r(n), 0, 7);
        ctx.fill();
        if (n === focus) { ctx.lineWidth = 2 / k; ctx.strokeStyle = pal.fg; ctx.stroke(); }
      }
      ctx.globalAlpha = 1;
      if (k > 2) {
        ctx.font = `${11 / k}px ${pal.mono}`; ctx.fillStyle = pal.muted;
        for (const n of nodes) if (vis.has(n) && (n.deg > 2 || n === focus)) ctx.fillText('#' + n.n, n.x + r(n) + 1.5, n.y + 3 / k);
      }
      ctx.restore();
    }
    const world = (cx, cy) => { const b = cv.getBoundingClientRect(); return [(cx - b.left - W / 2 - tx) / k, (cy - b.top - H / 2 - ty) / k]; };
    function pick(e) {
      const [x, y] = world(e.clientX, e.clientY); let best = null, bd = Infinity;
      for (const n of vis) { const d = (n.x - x) ** 2 + (n.y - y) ** 2; if (d < bd) { bd = d; best = n; } }
      return best && Math.sqrt(bd) < r(best) + 6 / k ? best : null;
    }
    function show(n) {
      if (!n) { tip.hidden = true; tip.classList.remove('pinned'); return; }
      tip.hidden = false;
      const pinned = n === pin;
      tip.classList.toggle('pinned', pinned);
      const groups = pinned ? REL.map(([, , label], i) => {
        const items = rel.get(n)[i].sort((a, b) => b.n - a.n);
        // One row per item, as a table: focus, number, status, title (one line, full on hover), size.
        return items.length ? `<div class="rel"><span class="h">${label} <em>${items.length}</em></span><ul>` + items.map(m =>
          `<li><button type="button" class="go" data-n="${m.n}" title="Show #${m.n} in the graph" aria-label="Show #${m.n} in the graph">◎</button>` +
          `<a class="num" href="${url(m)}" target="_blank" rel="noopener">${m.pr ? '<i>PR</i>' : ''}#${m.n}</a>` +
          `<span class="st ${esc(m.status)}">${esc(m.status.replace('pr-', ''))}</span>` +
          `<span class="t" title="${esc(m.title)}">${esc(m.title)}</span><span class="sz">${shortSize(m)}</span></li>`).join('') + '</ul></div>' : '';
      }).join('') : '';
      tip.innerHTML = (pinned ? `<button type="button" class="x" aria-label="Unpin">×</button>` : '') +
        `<b>${pinned ? `<a href="${url(n)}" target="_blank" rel="noopener">${n.pr ? 'PR ' : ''}#${n.n} ↗</a>` : `${n.pr ? 'PR ' : ''}#${n.n}`}</b> ${esc(n.title)}<div class="lb"><span>${esc(n.status)}</span>` +
        `<span>opened ${esc(n.created)}</span>${n.merged ? `<span>merged ${esc(n.merged)}</span>` : n.closed ? `<span>closed ${esc(n.closed)}</span>` : ''}` +
        n.labels.map(l => `<span>${esc(l)}</span>`).join('') + (n.milestone ? `<span>${esc(n.milestone)}</span>` : '') +
        `<span>${nb.get(n).size} linked · ${n.comments} comments</span><span>${sizeText(n)}</span></div>` +
        (pinned ? `<div class="rels">${groups || '<p class="note">No links.</p>'}</div>` : '<div class="note">Click to pin and list its links.</div>');
    }
    tip.addEventListener('click', e => {
      if (e.target.closest('.x')) { pinTo(null); return; }
      const b = e.target.closest('button.go'); if (!b) return;
      const m = byN.get(+b.dataset.n);
      if (!vis.has(m)) { if (m.pr) $('g-pr').checked = true; else if (m.status === 'closed') $('g-closed').checked = true; else $('g-open').checked = true;
        $('g-iso').checked = true; $('ga').value = ''; refilter(); pal = palette(); legend(); results(); }
      tx = -m.x * k; ty = -m.y * k; pinTo(m);
    });
    function pinTo(n) { pin = n; show(pin || hover); history.replaceState(null, '', pin ? '#' + pin.n : location.pathname); draw(); }
    // pan and zoom
    let drag = null, moved = false;
    const pts = new Map();
    cv.addEventListener('pointerdown', e => { cv.setPointerCapture(e.pointerId); pts.set(e.pointerId, [e.clientX, e.clientY]); drag = [e.clientX, e.clientY, tx, ty]; moved = false; cv.classList.add('drag'); });
    cv.addEventListener('pointermove', e => {
      if (pts.size === 2 && pts.has(e.pointerId)) {
        const [a, b] = [...pts.values()]; const d0 = Math.hypot(a[0] - b[0], a[1] - b[1]);
        pts.set(e.pointerId, [e.clientX, e.clientY]); const [c, d] = [...pts.values()]; const d1 = Math.hypot(c[0] - d[0], c[1] - d[1]);
        if (d0) zoomAt((c[0] + d[0]) / 2, (c[1] + d[1]) / 2, d1 / d0); moved = true; return;
      }
      if (drag && pts.has(e.pointerId)) {
        const dx = e.clientX - drag[0], dy = e.clientY - drag[1];
        if (Math.abs(dx) + Math.abs(dy) > 3) moved = true;
        tx = drag[2] + dx; ty = drag[3] + dy; draw(); return;
      }
      const n = pick(e); if (n !== hover) { hover = n; if (!pin) show(n); draw(); }
    });
    const up = e => { pts.delete(e.pointerId); drag = null; cv.classList.remove('drag'); };
    cv.addEventListener('pointerup', e => { up(e); if (!moved) { const n = pick(e); pinTo(n && n !== pin ? n : null); } });
    cv.addEventListener('pointercancel', up);
    cv.addEventListener('pointerleave', () => { hover = null; if (!pin) show(null); draw(); });
    cv.addEventListener('dblclick', e => { const n = pick(e); if (n) window.open(`https://github.com/yrashk/ycxx/${n.pr ? 'pull' : 'issues'}/${n.n}`, '_blank', 'noopener'); });
    function zoomAt(cx, cy, f) {
        const b = cv.getBoundingClientRect(); const nk = Math.max(0.15, Math.min(10, k * f)); const g = nk / k;
        const px = cx - b.left - W / 2, py = cy - b.top - H / 2;
        tx = px - (px - tx) * g; ty = py - (py - ty) * g; k = nk; draw();
    }
    cv.addEventListener('wheel', e => { e.preventDefault(); zoomAt(e.clientX, e.clientY, Math.exp(-e.deltaY * 0.0015)); }, { passive: false });
    $('zin').addEventListener('click', () => { const b = cv.getBoundingClientRect(); zoomAt(b.left + W / 2, b.top + H / 2, 1.4); });
    $('zout').addEventListener('click', () => { const b = cv.getBoundingClientRect(); zoomAt(b.left + W / 2, b.top + H / 2, 1 / 1.4); });
    $('zfit').addEventListener('click', () => { k = 0.7; tx = ty = 0; draw(); });
    const changed = () => { refilter(); pal = palette(); legend(); sim.alpha(0.2).restart(); draw(); };
    for (const id of ['gc', 'g-open', 'g-closed', 'g-pr', 'g-iso', 'ga', 'l-closes', 'l-sub', 'l-mention']) $(id).addEventListener('change', changed);
    $('gs')?.addEventListener('change', () => {
      sizing = $('gs').value;
      sim.force('collide').radius(n => r(n) + 0.8);
      sim.alpha(0.35).restart();
      draw();
    });
    $('gq').addEventListener('input', () => { const s = q(); const n = /^\d+$/.test(s) && byN.get(+s); if (n && vis.has(n)) pinTo(n); else draw(); });
    // The theme picked or the system's changed (theme.js): draw with its colours.
    addEventListener('themechange', () => { pal = palette(); legend(); draw(); });
    new ResizeObserver(resize).observe(wrap);
    refilter(); pal = palette(); legend(); resize();
    const h = /^#(\d+)$/.exec(location.hash); if (h && byN.get(+h[1])) { const n = byN.get(+h[1]); if (!vis.has(n)) { $('g-closed').checked = true; $('g-iso').checked = true; refilter(); legend(); } pinTo(n); }
    results();
  }
})();
