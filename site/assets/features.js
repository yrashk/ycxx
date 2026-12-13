// The feature browser (ycxx.org/features/): filters, search and order over the rows the page
// already carries; the map fades the features the filters hide. State is kept in the URL's hash
// (#status=partial&std=C++20&q=lambda) so that a filtered view can be linked.
(() => {
  const rows = [...document.querySelectorAll('#frows .fr')];
  if (!rows.length) return;
  const box = document.getElementById('frows');
  const q = document.getElementById('fq'), group = document.getElementById('fg'), order = document.getElementById('fs');
  const sum = document.getElementById('fsum');
  const st = { status: new Set(), std: new Set() };
  const map = document.querySelector('#fb .tm-fig');
  const list = document.querySelector('.fb-list');
  const modes = document.querySelectorAll('.view-mode button');
  const reset = document.querySelector('.map-count button');
  const filters = document.querySelector('.fb-filters');
  document.querySelector('.map-controls').hidden = filters.hidden = false;
  function readHash() {
    const p = new URLSearchParams(location.hash.slice(1));
    st.status = new Set((p.get('status') || '').split(',').filter(Boolean));
    st.std = new Set((p.get('std') || '').split(',').filter(Boolean));
    const view = p.get('view');
    map.hidden = view === 'list' || (!view && (p.has('q') || p.has('order') || matchMedia('(max-width: 700px)').matches));
    q.value = p.get('q') || ''; group.value = p.get('group') || ''; order.value = p.get('order') || 'rank';
  }
  function writeHash() {
    const p = new URLSearchParams();
    if (st.status.size) p.set('status', [...st.status].join(','));
    if (st.std.size) p.set('std', [...st.std].join(','));
    if (q.value.trim()) p.set('q', q.value.trim());
    if (group.value) p.set('group', group.value);
    if (order.value !== 'rank') p.set('order', order.value);
    if (map.hidden) p.set('view', 'list');
    else if (p.has('q') || p.has('order') || matchMedia('(max-width: 700px)').matches) p.set('view', 'map');
    const h = p.toString();
    history.replaceState(null, '', h ? '#' + h : location.pathname);
  }
  function update() {
    list.hidden = !map.hidden;
    modes[0].setAttribute('aria-pressed', String(!map.hidden));
    modes[1].setAttribute('aria-pressed', String(map.hidden));
    order.parentNode.hidden = !map.hidden;
    reset.hidden = !(q.value || group.value || st.status.size || st.std.size || order.value !== 'rank');
    const words = q.value.trim().toLowerCase().replace(/^\[|\]$/g, '').split(/\s+/).filter(Boolean);
    const shown = new Set();
    const c = { done: 0, partial: 0, missing: 0 };
    for (const r of rows) {
      const ok = (!st.status.size || st.status.has(r.dataset.status)) && (!st.std.size || st.std.has(r.dataset.std)) &&
        (!group.value || r.dataset.group === group.value) && words.every(w => r.dataset.text.includes(w.replace(/^#/, '')));
      r.hidden = !ok;
      if (ok) { shown.add(r.id.slice(2)); c[r.dataset.status]++; }
    }
    const key = { rank: r => +r.dataset.rank, uses: r => -(+r.dataset.uses < 0 ? 1e12 : +r.dataset.uses), cov: r => +r.dataset.cov, name: r => r.dataset.name }[order.value];
    const sorted = [...rows].sort((a, b) => { const x = key(a), y = key(b); return x < y ? -1 : x > y ? 1 : (+a.dataset.rank - +b.dataset.rank); });
    for (const r of sorted) box.appendChild(r);
    for (const b of document.querySelectorAll('.fb .chip')) b.setAttribute('aria-pressed', st[b.dataset.f].has(b.dataset.v));
    sum.textContent = `${shown.size} of ${rows.length} features · ${c.done} done · ${c.partial} partial · ${c.missing} missing`;
    window.ycxxMap && window.ycxxMap.dim(shown.size === rows.length ? null : shown);
    writeHash();
  }
  document.querySelector('.fb-filters').addEventListener('click', e => {
    const b = e.target.closest('.chip'); if (!b) return;
    const s = st[b.dataset.f]; s.has(b.dataset.v) ? s.delete(b.dataset.v) : s.add(b.dataset.v); update();
  });
  modes.forEach((button, i) => button.addEventListener('click', () => {
    map.hidden = i === 1;
    update();
  }));
  reset.addEventListener('click', () => {
    st.status.clear(); st.std.clear();
    q.value = group.value = '';
    order.value = 'rank';
    update();
    q.focus();
  });
  q.addEventListener('input', update); group.addEventListener('change', update); order.addEventListener('change', update);
  addEventListener('hashchange', () => { readHash(); update(); });
  readHash(); update();
})();
