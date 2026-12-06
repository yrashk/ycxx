// CHECKS: b-value take static-cast-i m-value x-value
#include "../coverage-checks.h"
// [class.conv.fct]/9, [over.match.copy], [over.match.conv]: a base's non-explicit conversion
// functions initialize by copy-initialization and pass arguments. [class.member.lookup]: a
// derived class's conversion function hides a base's only when both convert to the same type.
// [over.match.funcs.general]/4: an inherited conversion function's implicit object parameter
// is ranked as the derived class's, so the exact second standard conversion decides.
struct B {
  int v;
  operator bool() const { return v != 0; }
  operator int() const { return v; }
};
struct I : B {};

struct H : B {
  operator int() const { return v + 100; }  // hides B::operator int only
};

struct L : B {
  operator long() const { return 7; }
};

int take(int n) { return n; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  I i{{5}};
  bool b = i;
  int n = i;
  checks.fail_if("b-value", (!b || n != 5) ? true : false);
  checks.fail_if("take", (take(i) != 5) ? true : false);
  checks.fail_if("static-cast-i", (static_cast<int>(i) != 5) ? true : false);
  H h{{1}};
  int m = h;
  bool hb = h;
  checks.fail_if("m-value", (m != 101 || !hb) ? true : false);
  L l{{3}};
  int x = l;  // B::operator int: exact, against operator long's integral conversion
  long y = l;
  checks.fail_if("x-value", (x != 3 || y != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
