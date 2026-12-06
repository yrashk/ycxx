// CHECKS: d-x t-x c-x v-f
#include "../../coverage-checks.h"
// #157, #309 [class.default.ctor], [expr.prim.lambda.closure]: a lambda in a default member
// initializer that a defaulted or an implicit default constructor runs.
// EXIT: 0
struct Defaulted { int x = [](int a) { return a; }(1); Defaulted() = default; };
template <class T> struct Templated { T x = [](T a) { return a; }(2); Templated() = default; };
struct Captures { int y = 4; int x = [this] { return y + 1; }(); Captures() = default; };
struct Dynamic { virtual int f() { return x; } int x = [](int a) { return a; }(6); };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Defaulted d;
  Templated<int> t;
  Captures c;
  Dynamic v;
  checks.check("d-x", bool(d.x == 1));
  checks.check("t-x", bool(t.x == 2));
  checks.check("c-x", bool(c.x == 5));
  checks.check("v-f", bool(v.f() == 6));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
