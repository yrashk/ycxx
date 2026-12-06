#include "transport.hpp"

long seen;

int main() {
  if (take(1, 2, 3, 4, 5, 6, Big{}, 7, Huge{}, 8) != 87654321) return 1;
  (void)make(42);
  return seen == 42 ? 0 : 2;
}
