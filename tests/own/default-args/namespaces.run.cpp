// CHECKS: geo-area-30 geo-area-10 geo-area-1000 geo-square area square outer-inner-depth depth
#include "../coverage-checks.h"
// ι (#300): a function declared with default arguments in a namespace, defined outside it with
// a qualified name, and called qualified, unqualified from inside the namespace, and unqualified
// through a using-directive. A default argument's names are looked up in the scope of the
// function's declaration, not the caller's ([dcl.fct.default]/1, /5, [namespace.udir],
// [basic.lookup]).
// EXIT: 0
namespace geo {
  int scale = 2;
  enum Unit { cm = 1, m = 100 };
  int area(int w, int h = scale + 1, Unit u = cm);
  int square(int s = 4) { return area(s, s); }
}

int geo::area(int w, int h, Unit u) { return w * h * scale * u; }

int scale = 1000;  // not the `scale` that geo::area's default argument names

namespace outer {
  namespace inner {
    int depth(int d = 2) { return d; }
  }
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("geo-area-30", (geo::area(5) != 30) ? true : false);
  checks.fail_if("geo-area-10", (geo::area(5, 1) != 10) ? true : false);
  checks.fail_if("geo-area-1000", (geo::area(5, 1, geo::m) != 1000) ? true : false);
  checks.fail_if("geo-square", (geo::square() != 32) ? true : false);
  using namespace geo;
  checks.fail_if("area", (area(2) != 12) ? true : false);
  checks.fail_if("square", (square(1) != 2) ? true : false);
  checks.fail_if("outer-inner-depth", (outer::inner::depth() != 2) ? true : false);
  using namespace outer::inner;
  checks.fail_if("depth", (depth() != 2 || depth(9) != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
