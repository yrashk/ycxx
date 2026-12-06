#include "transport.hpp"

int main() {
  if (scan(0, E{}, first, second) != 1 || scan(0, D3{}, W{}, first, second) != 1) return 1;
  long (*volatile through)(long, E, long, W, ...) = fixed;
  if (fixed(1, E{}, 2, W{}, 3L) != 123 || through(4, E{}, 5, W{}, 6L) != 456) return 2;
  if (stack(0, 0, 0, 0, 0, 1, E{}, 2, D3{}, 3L) != 24) return 3;
  long (*volatile direct)(long, E, long, W, long) = plain;
  E (*volatile maker)(long, ...) = make;
  if (direct(1, make(1, E{}, 2L), 2, W{}, 3) != 123 || plain(4, maker(1, W{}), 5, W{}, 6) != 456) return 4;
  return 0;
}
