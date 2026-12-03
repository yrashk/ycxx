// Tabs that show one panel at a time (ycxx.org/pipeline/: one panel per target). A tab is a link
// to its panel's id; the URL's hash selects one on load.
(() => {
  const tabs = [...document.querySelectorAll('.tabs a')];
  if (!tabs.length) return;
  function select(id) {
    for (const t of tabs) {
      const on = t.hash === '#' + id;
      on ? t.setAttribute('aria-current', 'true') : t.removeAttribute('aria-current');
      const p = document.getElementById(t.hash.slice(1));
      if (p) p.hidden = !on;
    }
  }
  for (const t of tabs) t.addEventListener('click', e => { e.preventDefault(); select(t.hash.slice(1)); history.replaceState(null, '', t.hash); });
  const h = location.hash.slice(1);
  if (tabs.some(t => t.hash === '#' + h)) select(h);
})();
