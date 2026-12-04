// The feature map as a squarified treemap (ycxx.org/features/ and the home page). Each .tm
// element carries its data as an inline <script type="application/json">, one object per
// feature (sitegen/features.py map_data). A tile's area is the feature's usage impact and its
// color its coverage, as on the README's map: missing red, a neutral gray at one half, done
// blue, mixed in OKLab; a partial feature with too few applicable test cases is hatched.
// Hovering a tile shows what the feature is; a click opens its page. ycxxMap.dim(set) fades
// the tiles whose id is not in the set.
(() => {
  function squarify(items, x, y, w, h) {
    const out = [];
    const total = items.reduce((s, d) => s + d.v, 0);
    if (!total || w <= 0 || h <= 0) return out;
    const scale = (w * h) / total;
    let rest = items.map(d => ({ d, a: d.v * scale }));
    while (rest.length) {
      const short = Math.min(w, h);
      let row = [], best = Infinity, sum = 0;
      for (const it of rest) {
        const s = sum + it.a;
        const r = [...row, it];
        const mx = Math.max(...r.map(z => z.a)), mn = Math.min(...r.map(z => z.a));
        const worst = Math.max((short * short * mx) / (s * s), (s * s) / (short * short * mn));
        if (worst > best) break;
        best = worst; row = r; sum = s;
      }
      rest = rest.slice(row.length);
      if (w >= h) {
        const cw = sum / h; let cy = y;
        for (const it of row) { const ch = it.a / cw; out.push({ d: it.d, x, y: cy, w: cw, h: ch }); cy += ch; }
        x += cw; w -= cw;
      } else {
        const ch = sum / w; let cx = x;
        for (const it of row) { const c = it.a / ch; out.push({ d: it.d, x: cx, y, w: c, h: ch }); cx += c; }
        y += ch; h -= ch;
      }
    }
    return out;
  }
  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
  const maps = [];
  const color = c => c <= 0.5
    ? `color-mix(in oklab, var(--missing) ${Math.round((1 - c / 0.5) * 100)}%, var(--cov-mid))`
    : `color-mix(in oklab, var(--done) ${Math.round((c - 0.5) / 0.5 * 100)}%, var(--cov-mid))`;
  const tip = document.createElement('div');
  tip.className = 'tm-tip'; tip.hidden = true; tip.setAttribute('role', 'tooltip');
  document.body.appendChild(tip);
  function showTip(d, x, y) {
    const uses = d.u < 0 ? 'every program uses it' : `${d.u.toLocaleString()} uses in ${d.p} projects`;
    const ex = d.cases ? `${d.cases[0]} of ${d.cases[1]} conformance cases pass`
      : d.x[1] ? `${d.x[0]} of ${d.x[1]} draft examples pass` : 'no draft examples of its own';
    const cov = d.s === 'partial' ? (d.m ? ` · ${Math.round(d.c * 100)}% map score` : ' · coverage not measured') : '';
    tip.innerHTML = `<div class="tt-h"><b>${esc(d.n)}</b><span class="pill ${d.s}">${d.s}</span></div>` +
      `<div class="tt-m">#${d.r} · ${esc(d.g)} · since ${esc(d.std)}${cov}</div>` +
      (d.t ? `<p>${esc(d.t)}</p>` : '') + `<div class="tt-m">${uses} · ${ex}</div>`;
    tip.hidden = false;
    const w = tip.offsetWidth, h = tip.offsetHeight, pad = 14;
    let left = x + pad, top = y + pad;
    if (left + w > innerWidth - 8) left = x - w - pad;
    if (top + h > innerHeight - 8) top = y - h - pad;
    tip.style.left = Math.max(8, left) + 'px'; tip.style.top = Math.max(8, top) + 'px';
  }
  function draw(m) {
    const w = m.el.clientWidth, h = m.el.clientHeight;
    if (!w || !h || (w === m.w && h === m.h)) return;
    m.w = w; m.h = h;
    const rects = squarify(m.data, 0, 0, w, h);
    m.layer.innerHTML = rects.map(r => {
      const d = r.d;
      const label = r.w > 76 && r.h > 18 ? esc(d.n.slice(0, Math.floor(r.w / 6.4))) : '';
      return `<a class="c${d.s === 'partial' && !d.m ? ' hatch' : ''}" data-s="${d.s}" data-id="${d.id}" data-k="${m.data.indexOf(d)}" href="${m.root}features/${d.id}/" aria-label="${esc(d.n)}: ${d.s}"` +
        ` style="left:${r.x.toFixed(1)}px;top:${r.y.toFixed(1)}px;width:${r.w.toFixed(1)}px;height:${r.h.toFixed(1)}px;background-color:${color(d.c)}">${label}</a>`;
    }).join('');
    if (m.only) apply(m);
  }
  function apply(m) {
    for (const c of m.layer.children) c.classList.toggle('dim', !!m.only && !m.only.has(c.dataset.id));
  }
  for (const el of document.querySelectorAll('.tm')) {
    const src = el.querySelector('script[type="application/json"]');
    if (!src) continue;
    const data = JSON.parse(src.textContent).sort((a, b) => b.v - a.v);
    const layer = document.createElement('div');
    layer.style.cssText = 'position:absolute;inset:0';
    el.appendChild(layer);
    const m = { el, layer, data, root: el.dataset.root || '', w: 0, h: 0, only: null };
    maps.push(m);
    layer.addEventListener('pointermove', e => { const c = e.target.closest('.c'); if (c) showTip(m.data[+c.dataset.k], e.clientX, e.clientY); else tip.hidden = true; });
    layer.addEventListener('pointerleave', () => { tip.hidden = true; });
    layer.addEventListener('focusin', e => { const c = e.target.closest('.c'); if (c) { const b = c.getBoundingClientRect(); showTip(m.data[+c.dataset.k], b.left, b.bottom); } });
    layer.addEventListener('focusout', () => { tip.hidden = true; });
  }
  const ro = new ResizeObserver(() => maps.forEach(draw));
  maps.forEach(m => ro.observe(m.el));
  window.ycxxMap = { dim(set) { for (const m of maps) { m.only = set; apply(m); } } };
})();
