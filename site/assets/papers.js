// Keep the full tables available for comparison and direct links.
(() => {
  const search = document.querySelector('.paper-search');
  const input = search.querySelector('input');
  const results = search.querySelector('.paper-results');
  const rows = [];
  let group, stage;
  for (const el of document.querySelectorAll('.pp-page h2, .pp-page h3, .pp tbody tr')) {
    if (el.matches('h2')) {
      group = el.textContent;
      stage = '';
    } else if (el.matches('h3')) {
      stage = ' · ' + el.firstChild.textContent.trim();
    } else {
      const cells = Array.from(el.cells, cell => cell.textContent.trim());
      el.id ||= 'paper-' + rows.length;
      rows.push({id:el.id, group:group + stage, title:cells[1], number:el.cells[0].querySelector('a')?.textContent || cells[0],
        terms:[group,stage,...cells].join(' ').toLowerCase()});
    }
  }
  if (!rows.length) return;
  search.hidden = false;
  input.oninput = () => {
    const term = input.value.trim().toLowerCase();
    const found = rows.filter(row => row.terms.includes(term));
    search.querySelector('output').textContent = found.length + ' / ' + rows.length;
    results.replaceChildren();
    if (!term) return;
    if (!found.length) results.textContent = 'No matches in this build.';
    for (const row of found) {
      const link = document.createElement('a');
      link.href = '#' + row.id;
      const meta = document.createElement('small');
      meta.textContent = row.number + ' · ' + row.group;
      link.append(meta, row.title);
      results.append(link);
    }
  };
  input.oninput();
})();
