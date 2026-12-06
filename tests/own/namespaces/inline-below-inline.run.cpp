// CHECKS: f-result g-result h-result s-u s-r-v s-w
#include "../coverage-checks.h"
// #153, from the <iostream> chain (#776): a namespace `r` inside an inline namespace keeps its own
// inline namespace set, so qualified lookup into `r` finds `c`'s members however `r` is named
// ([namespace.def.general]/7, [namespace.qual]). libycxx's `std::__y1::ranges::__cpo` is this shape.
// EXIT: 0
namespace s { inline namespace y { namespace r { inline namespace c { int im = 3; } } } }
int f() { return s::r::im; }
int g() { return s::y::r::im; }
int h() { return s::y::r::c::im; }
namespace s { inline namespace y { int u() { return r::im + 1; } } }  // unqualified, from inside s::y
namespace s { inline namespace y { namespace r { int v() { return im + 2; } } } }
namespace s { int w() { return r::im + 3; } }
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f() != 3) ? true : false);
  checks.fail_if("g-result", (g() != 3) ? true : false);
  checks.fail_if("h-result", (h() != 3) ? true : false);
  checks.fail_if("s-u", (s::u() != 4 || s::y::u() != 4) ? true : false);
  checks.fail_if("s-r-v", (s::r::v() != 5) ? true : false);
  checks.fail_if("s-w", (s::w() != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
