#include "transport.hpp"

int events;

// An empty class with a user-provided destructor passes by the address of the caller's object
// (#641): the provider sees the constructor's value, and the caller destroys the argument at the
// end of the full-expression.
int main() {
  int ref = 6;
  const Word result = transport(1, 2, 3, 4, 5, Tag(3), static_cast<int&&>(ref), 8);
  return result == 1 + 4 + 9 + 16 + 25 + 6 + 8 + 3 && events == 37 ? 0 : 1;
}
