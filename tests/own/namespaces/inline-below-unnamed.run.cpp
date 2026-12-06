// CHECKS: a-b-x a-b-c-x a-f
#include "../coverage-checks.h"
// #153: as with an inline namespace, a namespace inside an unnamed one keeps its own inline
// namespace set ([namespace.unnamed], [namespace.def.general]/7).
// EXIT: 0
namespace a { namespace { namespace b { inline namespace c { int x = 9; } } } }
namespace a { int f() { return b::x; } }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("a-b-x", (a::b::x != 9) ? true : false);
  checks.fail_if("a-b-c-x", (a::b::c::x != 9) ? true : false);
  checks.fail_if("a-f", (a::f() != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
