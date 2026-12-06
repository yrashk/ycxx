// CHECKS: a-h a-k q-r-m
#include "../coverage-checks.h"
// #153: inline-ness belongs to the namespace, not to a definition ([namespace.def.general]/7): an
// extension of an inline namespace written without `inline` still adds members of the enclosing one.
// EXIT: 0
namespace a { inline namespace b {} }
namespace a { namespace b { int h() { return 5; } } }
namespace a::b { int k() { return 6; } }
namespace q { inline namespace v { namespace r { inline namespace c {} } } }
namespace q::v::r::c { int m() { return 7; } }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("a-h", (a::h() != 5 || a::b::h() != 5) ? true : false);
  checks.fail_if("a-k", (a::k() != 6) ? true : false);
  checks.fail_if("q-r-m", (q::r::m() != 7 || q::v::r::m() != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
