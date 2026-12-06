(() => {
  const filters = document.querySelector('.case-filters');
  const query = document.getElementById('case-query');
  const verdict = document.getElementById('case-verdict');
  const count = document.getElementById('case-match-count');
  const programs = Array.from(document.querySelectorAll('[data-case-path]'), program => ({
    program,
    rows: Array.from(program.querySelectorAll('[data-case-result]'), row => ({
      row,
      text: `${program.dataset.casePath} ${row.dataset.caseSearch}`.toLowerCase(),
    })),
  }));

  let filtering = false;
  function update() {
    const terms = query.value.toLowerCase().trim().split(/\s+/).filter(Boolean);
    const selected = verdict.value;
    const active = terms.length > 0 || selected !== '';
    let matches = 0;
    for (const { program, rows } of programs) {
      let visible = false;
      for (const { row, text } of rows) {
        const match = (!selected || row.dataset.caseResult === selected) &&
          terms.every(term => text.includes(term));
        row.hidden = !match;
        visible ||= match;
        if (match) matches += 1;
      }
      program.hidden = !visible;
      if (active || filtering) program.open = active && visible;
    }
    filtering = active;
    count.hidden = !active;
    count.textContent = `${matches.toLocaleString()} ${matches === 1 ? 'case' : 'cases'}`;
  }

  let pending = 0;
  query.addEventListener('input', () => {
    cancelAnimationFrame(pending);
    pending = requestAnimationFrame(update);
  });
  verdict.addEventListener('change', update);
  filters.hidden = false;
})();
