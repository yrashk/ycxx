// CHECKS: geo-manhattan geo-shapes-area geo-shapes-perimeter geo-value geo-global-value counter-n
// CHECKS: geo-own-value value
#include "../coverage-checks.h"
// δ s4 (#86): namespaces holding functions, variables and structs, qualified names, nested
// namespaces with `namespace a::b {}`, reopening a namespace, out-of-namespace definitions by a
// qualified name, `::x` for the global one, and a namespace member hiding a global
// ([basic.namespace], [namespace.def], [basic.lookup.qual], [namespace.memdef]).
// EXIT: 0
int value = 1;

namespace geo {
  int value = 2;
  struct Point { int x, y; };
  int manhattan(const Point& a, const Point& b);
  int global_value() { return ::value; }
  int own_value() { return value; }
}

namespace geo::shapes {
  struct Square { geo::Point corner; int side; };
  int area(const Square& s) { return s.side * s.side; }
}

namespace geo {  // reopened
  int abs(int v) { return v < 0 ? -v : v; }
  namespace shapes {
    int perimeter(const Square& s) { return 4 * s.side; }
  }
}

int geo::manhattan(const Point& a, const Point& b) { return abs(a.x - b.x) + abs(a.y - b.y); }

namespace counter {
  int n = 0;
  void bump() { ++n; }
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  geo::Point a = {1, 5}, b = {4, 1};
  checks.fail_if("geo-manhattan", (geo::manhattan(a, b) != 7) ? true : false);
  geo::shapes::Square sq = {{0, 0}, 3};
  checks.fail_if("geo-shapes-area", (geo::shapes::area(sq) != 9) ? true : false);
  checks.fail_if("geo-shapes-perimeter", (geo::shapes::perimeter(sq) != 12) ? true : false);
  checks.fail_if("geo-value", (geo::value != 2 || ::value != 1 || value != 1) ? true : false);
  checks.fail_if("geo-global-value", (geo::global_value() != 1 || geo::own_value() != 2) ? true : false);
  counter::bump();
  counter::bump();
  checks.fail_if("counter-n", (counter::n != 2) ? true : false);
  geo::value = 20;
  checks.fail_if("geo-own-value", (geo::own_value() != 20) ? true : false);
  int value = 3;  // hides ::value in this block
  checks.fail_if("value", (value != 3 || ::value != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
