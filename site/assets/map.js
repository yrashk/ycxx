// The feature map as a squarified treemap (ycxx.org/features/ and the home page). Each .tm
// element carries its data as an inline <script type="application/json">: [{id, n, s, v, r}],
// feature id, name, status, size (the feature map's usage impact) and rank. Tiles link to the
// feature's page; ycxxMap.dim(set) fades the tiles whose id is not in the set.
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
  function draw(m) {
    const w = m.el.clientWidth, h = m.el.clientHeight;
    if (!w || !h || (w === m.w && h === m.h)) return;
    m.w = w; m.h = h;
    const rects = squarify(m.data, 0, 0, w, h);
    m.layer.innerHTML = rects.map(r => {
      const d = r.d;
      const label = r.w > 76 && r.h > 18 ? esc(d.n.slice(0, Math.floor(r.w / 6.4))) : '';
      return `<a class="c" data-s="${d.s}" data-id="${d.id}" href="${m.root}features/${d.id}/" title="#${d.r} ${esc(d.n)} · ${d.s}"` +
        ` style="left:${r.x.toFixed(1)}px;top:${r.y.toFixed(1)}px;width:${r.w.toFixed(1)}px;height:${r.h.toFixed(1)}px">${label}</a>`;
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
    maps.push({ el, layer, data, root: el.dataset.root || '', w: 0, h: 0, only: null });
  }
  const ro = new ResizeObserver(() => maps.forEach(draw));
  maps.forEach(m => ro.observe(m.el));
  window.ycxxMap = { dim(set) { for (const m of maps) { m.only = set; apply(m); } } };
})();
