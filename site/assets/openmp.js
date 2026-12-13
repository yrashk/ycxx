(() => {
  const box = document.querySelector('.lookup');
  const input = box.querySelector('input');
  const rows = [...document.querySelectorAll('.omp-results tbody tr')];
  function update() {
    const words = input.value.toLowerCase().trim().split(/\s+/);
    let count = 0;
    for (const row of rows) {
      const text = row.textContent.toLowerCase();
      row.hidden = !words.every(word => text.includes(word));
      if (!row.hidden) count++;
    }
    box.querySelector('output').textContent = count + ' / ' + rows.length;
  }
  // A map tile can point to a row excluded by the current filter.
  document.querySelector('.tm').addEventListener('click', event => {
    if (event.target.closest('a')) { input.value = ''; update(); }
  });
  box.hidden = false;
  input.addEventListener('input', update);
  update();
})();
