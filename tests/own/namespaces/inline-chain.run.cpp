// CHECKS: a-b-x a-b-c-x a-b-c-d-x a-b-y
#include "../coverage-checks.h"
// #153: members of nested inline namespaces are members of every namespace above them up to the
// first one that is not inline ([namespace.def.general]/7): `x` is found in `a::b::c` as well as in
// `a::b`.
// EXIT: 0
namespace a::b::inline c::inline d { int x = 7; }
namespace a { namespace b { inline namespace c { inline namespace d { int y() { return x + 1; } } } } }
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("a-b-x", (a::b::x != 7) ? true : false);
  checks.fail_if("a-b-c-x", (a::b::c::x != 7) ? true : false);
  checks.fail_if("a-b-c-d-x", (a::b::c::d::x != 7) ? true : false);
  checks.fail_if("a-b-y", (a::b::y() != 8 || a::b::c::y() != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
