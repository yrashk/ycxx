// The grouped SVG is shared with the README. Enhance its links with details and filter dimming.
(() => {
  const tip = document.createElement('div');
  tip.className = 'tm-tip';
  tip.hidden = true;
  tip.setAttribute('role', 'tooltip');
  document.body.appendChild(tip);

  const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
  const hide = () => { tip.hidden = true; };
  function showTip(d, measured, x, y) {
    const uses = d.programs !== undefined ? (d.programs ? `${d.programs} selected test programs` : 'median tile area')
      : d.core ? 'every program uses it'
        : d.u === null ? 'usage not measured' : `${d.u.toLocaleString()} uses in ${d.p} projects`;
    const verdict = measured ? 'pass' : 'expected to pass';
    const draft = d.x[1] ? `${d.x[0]} of ${d.x[1]} draft examples ${verdict}` : '';
    const cases = d.cases[1] ? `${d.cases[0]} of ${d.cases[1]} conformance cases ${verdict}` : '';
    const cov = d.s === 'partial' ? (d.m ? ` · ${Math.round(d.c * 100)}% map score` : ' · coverage not measured') : '';
    const since = d.std ? ` · since ${esc(d.std)}` : '';
    tip.innerHTML = `<div class="tt-h"><b>${esc(d.n)}</b><span class="pill ${d.s}">${d.s}</span></div>` +
      `<div class="tt-m">#${d.r} · ${esc(d.g)}${since}${cov}</div>` +
      (d.t ? `<p>${esc(d.t)}</p>` : '') + `<div class="tt-m">${[uses, draft, cases].filter(Boolean).join(' · ')}</div>`;
    tip.hidden = false;
    const w = tip.offsetWidth, h = tip.offsetHeight, pad = 14;
    let left = x + pad, top = y + pad;
    if (left + w > innerWidth - 8) left = x - w - pad;
    if (top + h > innerHeight - 8) top = y - h - pad;
    tip.style.left = Math.max(8, left) + 'px';
    tip.style.top = Math.max(8, top) + 'px';
  }

  for (const map of document.querySelectorAll('.tm')) {
    const data = JSON.parse(map.querySelector('script[type="application/json"]').textContent);
    const measured = map.dataset.state === 'measured';
    map.addEventListener('pointermove', e => {
      if (e.pointerType === 'touch') return;
      const tile = e.target.closest('.tm-tile');
      if (tile) showTip(data[tile.dataset.id], measured, e.clientX, e.clientY);
      else hide();
    });
    map.addEventListener('focusin', e => {
      const tile = e.target.closest('.tm-tile');
      if (!tile) return;
      const b = tile.getBoundingClientRect();
      showTip(data[tile.dataset.id], measured, b.left, b.bottom);
    });
    map.addEventListener('pointerleave', hide);
    map.addEventListener('focusout', hide);
    map.addEventListener('scroll', hide);
    map.addEventListener('keydown', e => { if (e.key === 'Escape') hide(); });
  }
  window.ycxxMap = {
    dim(set) {
      for (const tile of document.querySelectorAll('.tm-tile')) {
        tile.classList.toggle('dim', !!set && !set.has(tile.dataset.id));
      }
    },
  };
})();
