// Filters a table (ycxx.org/compatibility/): status chips and a search over each row's
// data-status and data-text.
(() => {
  const rows = [...document.querySelectorAll('#crows .cd')];
  if (!rows.length) return;
  const q = document.getElementById('cq'), sum = document.getElementById('csum');
  const on = new Set();
  function update() {
    const words = q.value.trim().toLowerCase().split(/\s+/).filter(Boolean);
    let n = 0;
    for (const r of rows) {
      const ok = (!on.size || on.has(r.dataset.status)) && words.every(w => r.dataset.text.includes(w));
      r.hidden = !ok; n += ok;
    }
    sum.textContent = `${n} of ${rows.length} divergences`;
  }
  document.getElementById('cchips').addEventListener('click', e => {
    const b = e.target.closest('.chip'); if (!b) return;
    on.has(b.dataset.v) ? on.delete(b.dataset.v) : on.add(b.dataset.v);
    b.setAttribute('aria-pressed', on.has(b.dataset.v)); update();
  });
  q.addEventListener('input', update);
  update();
})();
