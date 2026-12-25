(() => {
  const lookup = document.querySelector('.lookup');
  const input = lookup.querySelector('input');
  const groups = document.querySelectorAll('.entries');
  const cards = [...document.querySelectorAll('.entries .card')];
  const filter = () => {
    const words = input.value.trim().toLowerCase().split(/\s+/);
    let count = 0;
    for (const card of cards) {
      const text = (card.textContent + ' ' + card.getAttribute('href')).toLowerCase();
      card.hidden = !words.every(word => text.includes(word));
      if (!card.hidden) count++;
    }
    groups.forEach(group => { group.hidden = !group.querySelector('.card:not([hidden])'); });
    lookup.querySelector('output').textContent = count + ' / ' + cards.length;
    document.querySelector('.empty').hidden = count !== 0;
  };
  input.addEventListener('input', filter);
  lookup.hidden = false;
  filter();
})();
