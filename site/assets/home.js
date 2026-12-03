// The home page's terminal: replays its lines one at a time, then holds. The lines are in the
// page (a recorded CI trace, or a labelled example), so without scripts it shows all of them.
(() => {
  const term = document.getElementById('term');
  if (!term || matchMedia('(prefers-reduced-motion: reduce)').matches) return;
  const lines = [...term.children];
  lines.forEach(l => { l.hidden = true; });
  let i = 0;
  const cur = document.createElement('span'); cur.className = 'cur';
  (function step() {
    if (i >= lines.length) { setTimeout(() => { lines.forEach(l => { l.hidden = true; }); i = 0; step(); }, 6000); return; }
    lines[i].hidden = false; lines[i].appendChild(cur); i++;
    setTimeout(step, i === 1 ? 900 : 480);
  })();
})();
