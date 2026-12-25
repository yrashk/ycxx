// Search names and stable clause IDs without losing the overview on reset.
(() => {
  const lookup = document.querySelector('.lookup');
  const input = lookup.querySelector('input');
  const overview = document.querySelector('.dc-chapters');
  const chapters = [...document.querySelectorAll('.dc-chapter')].map(panel => ({
    panel, title: panel.querySelector('summary b').textContent.toLowerCase(),
    rows: [...panel.querySelectorAll('tbody tr')].map(row => ({
      row, name: (row.cells[0].textContent + ' ' + row.cells[1].textContent).toLowerCase()
    }))
  }));
  function search() {
    const query = input.value.trim().toLowerCase();
    let count = 0;
    for (const {panel, title, rows} of chapters) {
      const whole = title.includes(query);
      let visible = whole;
      for (const {row, name} of rows) {
        row.hidden = !whole && !name.includes(query);
        if (!row.hidden) { visible = true; count++; }
      }
      panel.hidden = !visible;
      panel.open = !!query && visible;
    }
    overview.hidden = overview.nextElementSibling.hidden = !!query;
    lookup.querySelector('output').textContent = query ? count + ' rows' : '';
  }
  lookup.hidden = false;
  input.addEventListener('input', search);
  if (input.value) search();
})();
