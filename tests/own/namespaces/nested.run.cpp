// CHECKS: a-b-f a-g a-b-c-h a-b-f2 p-r-s h-result
#include "../coverage-checks.h"
// #153, ι (#337): nested namespace definitions (C++17, [namespace.def]): `namespace a::b { }`
// declares `a` in the enclosing namespace and `b` in `a`, and reopens either if it exists; members
// are found qualified and, from inside, unqualified ([basic.lookup.unqual]).
// EXIT: 0
namespace a::b { int f() { return 1; } }
namespace a { int g() { return b::f() + 1; } }      // `a` exists after `namespace a::b`
namespace a::b::c { int h() { return f() + g() + 10; } }
namespace a::b { int f2() { return c::h(); } }      // reopened
namespace p { int q = 4; }
namespace p::r { int s() { return q + 1; } }         // `p` reopened, its members visible
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("a-b-f", (a::b::f() != 1) ? true : false);
  checks.fail_if("a-g", (a::g() != 2) ? true : false);
  checks.fail_if("a-b-c-h", (a::b::c::h() != 13) ? true : false);
  checks.fail_if("a-b-f2", (a::b::f2() != 13) ? true : false);
  checks.fail_if("p-r-s", (p::r::s() != 5) ? true : false);
  using namespace a::b::c;
  checks.fail_if("h-result", (h() != 13) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
