// The pipeline page's flow view (ycxx.org/pipeline/): ribbons from each function's lines in the
// source to its L1 IR, from there to its L2 IR and on to its machine code, drawn on a transparent
// SVG over the four columns. The spans come from the trace (data-fns); hovering a function's
// lines or one of its blocks lights its whole path. Redrawn whenever the view changes size
// (a tab shown, the window resized) or a block scrolls.
(() => {
  const NS = 'http://www.w3.org/2000/svg';
  const HUES = ['#3b82f6', '#e0457b', '#f59e0b', '#10b981', '#8b5cf6', '#06b6d4', '#ef4444', '#84cc16'];
  function ribbon(a, b, k) {
    // a, b: {x, y1, y2}; the band leaves a's right edge and enters b's left edge.
    const m = (a.x + b.x) / 2;
    return `M${a.x},${a.y1} C${m},${a.y1} ${m},${b.y1} ${b.x},${b.y1} L${b.x},${b.y2} C${m},${b.y2} ${m},${a.y2} ${a.x},${a.y2} Z`;
  }
  for (const flow of document.querySelectorAll('.flow')) {
    const svg = flow.querySelector('.flow-svg');
    const fns = JSON.parse(flow.dataset.fns);
    const cols = [...flow.querySelectorAll('.fcol')];
    function draw() {
      svg.replaceChildren();
      if (getComputedStyle(svg).display === 'none' || !flow.offsetParent) return;
      const box = flow.getBoundingClientRect();
      svg.setAttribute('width', box.width); svg.setAttribute('height', box.height);
      svg.setAttribute('viewBox', `0 0 ${box.width} ${box.height}`);
      const rel = r => ({ l: r.left - box.left, r: r.right - box.left, t: r.top - box.top, b: r.bottom - box.top });
      fns.forEach((f, j) => {
        const lines = [...cols[0].querySelectorAll(`.ln[data-fn="${j}"]`)];
        if (!lines.length) return;
        const first = rel(lines[0].getBoundingClientRect()), last = rel(lines[lines.length - 1].getBoundingClientRect());
        const pre = rel(cols[0].querySelector('pre').getBoundingClientRect());
        let prev = { x: pre.r, y1: first.t, y2: last.b };
        const hue = HUES[j % HUES.length];
        for (let c = 1; c < cols.length; c++) {
          const blk = cols[c].querySelector(`.blk[data-fn="${j}"]`);
          if (!blk) break;
          const r = rel(blk.getBoundingClientRect());
          const g = document.createElementNS(NS, 'path');
          g.setAttribute('d', ribbon(prev, { x: r.l, y1: r.t, y2: r.b }));
          g.setAttribute('fill', hue); g.setAttribute('stroke', hue);
          g.dataset.fn = j;
          svg.appendChild(g);
          prev = { x: r.r, y1: r.t, y2: r.b };
        }
      });
    }
    function light(j) {
      flow.classList.toggle('hl', j != null);
      for (const el of flow.querySelectorAll('[data-fn]')) el.classList.toggle('on', j != null && el.dataset.fn === String(j));
      for (const g of svg.children) g.classList.toggle('on', j != null && g.dataset.fn === String(j));
    }
    flow.addEventListener('mouseover', e => { const el = e.target.closest('[data-fn]'); light(el ? el.dataset.fn : null); });
    flow.addEventListener('mouseleave', () => light(null));
    flow.addEventListener('focusin', e => { const el = e.target.closest('[data-fn]'); light(el ? el.dataset.fn : null); });
    new ResizeObserver(draw).observe(flow);
    for (const pre of flow.querySelectorAll('pre')) pre.addEventListener('scroll', draw, { passive: true });
    // Each function's source lines take its ribbon's color.
    fns.forEach((f, j) => flow.style.setProperty(`--fn${j}`, HUES[j % HUES.length]));
    draw();

    // On a narrow screen the columns stack and there is no room for ribbons, so the flow follows
    // one function at a time, top to bottom: its source lines, then what each stage made of it,
    // joined by flowing connectors. Chips above the source (or a tap on a source line) pick it.
    const STEPS = ['lowered to L1 IR', 'lowered to L2 IR', 'code generated'];
    cols.slice(1).forEach((c, i) => { c.dataset.step = STEPS[i] || ''; });
    const pick = document.createElement('div');
    pick.className = 'flow-pick';
    pick.setAttribute('role', 'tablist');
    pick.setAttribute('aria-label', 'Follow a function through the pipeline');
    const chips = fns.map((f, j) => {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'flow-chip';
      b.setAttribute('role', 'tab');
      b.style.setProperty('--hue', HUES[j % HUES.length]);
      b.textContent = f.name;
      b.addEventListener('click', () => choose(j, true));
      pick.append(b);
      return b;
    });
    flow.before(pick);
    function choose(j, scroll) {
      flow.dataset.pick = String(j);
      flow.style.setProperty('--pick', HUES[j % HUES.length]);
      for (const el of flow.querySelectorAll('[data-fn]')) el.classList.toggle('pick', el.dataset.fn === String(j));
      chips.forEach((b, k) => b.setAttribute('aria-selected', String(k === j)));
      chips[j]?.scrollIntoView({ block: 'nearest', inline: 'center', behavior: scroll ? 'smooth' : 'auto' });
      // Bring the function's first line into view inside the source block.
      const first = cols[0].querySelector(`.ln[data-fn="${j}"]`), pre = cols[0].querySelector('pre');
      if (first && pre) pre.scrollTop = Math.max(0, first.offsetTop - pre.offsetTop - 12);
    }
    cols[0].addEventListener('click', e => {
      const ln = e.target.closest('.ln[data-fn]');
      if (ln && matchMedia('(max-width: 1100px)').matches) choose(Number(ln.dataset.fn), true);
    });
    // Start with the function the edit changed, which the badges are about.
    const edited = cols[0].querySelector('.ln.edited[data-fn]');
    choose(edited ? Number(edited.dataset.fn) : 0, false);
    const bar = document.querySelector('.mobile-bar');
    const sticky = () => document.documentElement.style.setProperty('--sticky-top', `${bar && bar.offsetHeight ? bar.offsetHeight : 0}px`);
    sticky();
    addEventListener('resize', sticky);
  }
})();
