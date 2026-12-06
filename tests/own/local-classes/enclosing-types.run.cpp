// CHECKS: sizeof-x x-c x-total-1 x-total-1-2
#include "../coverage-checks.h"
// Local classes (#117), spec-only: names of types and enumerators declared earlier in the enclosing
// block (a typedef, an alias-declaration, an enumeration and its enumerators) are found from
// inside a local class ([class.local], [basic.scope.block], [basic.lookup.unqual]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  typedef long Wide;
  using Small = short;
  enum Color { red = 3, green = 5, blue = 7 };
  enum class Mode { on = 11, off = 13 };
  struct S {
    Wide w;
    Small s;
    Color c = green;
    Mode m = Mode::off;
    int total() const { return static_cast<int>(w) + s + c + static_cast<int>(m) + blue; }
  };
  S x{1, 2};
  checks.fail_if("sizeof-x", (sizeof(x.w) != sizeof(long) || sizeof(x.s) != sizeof(short)) ? true : false);
  checks.fail_if("x-c", (x.c != green || x.m != Mode::off) ? true : false);
  checks.fail_if("x-total-1", (x.total() != 1 + 2 + 5 + 13 + 7) ? true : false);
  x.c = red;
  checks.fail_if("x-total-1-2", (x.total() != 1 + 2 + 3 + 13 + 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
