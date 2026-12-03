// The home page's recorded session (data/demo.cast, tools/site/demo-record) in asciinema-player
// (assets/vendor, Apache-2.0). It starts when it scrolls into view and loops.
(() => {
  const el = document.getElementById('demo');
  if (!el || !window.AsciinemaPlayer) return;
  const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const player = AsciinemaPlayer.create(el.dataset.cast, el, {
    fit: 'width', loop: true, idleTimeLimit: 2.5, preload: true, poster: 'npt:0:28',
    theme: 'ycxx', controls: true,
  });
  if (reduce) return;
  let started = false;
  new IntersectionObserver(entries => {
    for (const e of entries) {
      if (e.isIntersecting && !started) { started = true; player.play(); }
    }
  }, { threshold: 0.4 }).observe(el);
})();
