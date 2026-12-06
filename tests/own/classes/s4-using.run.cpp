// CHECKS: length md-twice square cube hidden lib-version lib-v1-version d-twice
#include "../coverage-checks.h"
// δ s4 (#86): `using namespace` directives at namespace and block scope, `using a::f;`
// declarations, namespace aliases, inline namespaces, and unnamed namespaces
// ([namespace.udir], [namespace.udecl], [namespace.alias], [namespace.unnamed],
// [namespace.def]).
// EXIT: 0
namespace math {
  int square(int v) { return v * v; }
  int cube(int v) { return v * v * v; }
  namespace detail {
    int twice(int v) { return 2 * v; }
  }
}

namespace text {
  int length(const char* s) {
    int n = 0;
    while (s[n] != 0) n++;
    return n;
  }
}

namespace lib {
  inline namespace v2 {
    int version() { return 2; }
  }
  namespace v1 {
    int version() { return 1; }
  }
}

namespace {
  int hidden = 42;
  int helper() { return hidden + 1; }
}

namespace md = math::detail;

using namespace text;

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("length", (length("four") != 4) ? true : false);  // via the directive at namespace scope
  checks.fail_if("md-twice", (md::twice(21) != 42) ? true : false);
  using math::square;
  checks.fail_if("square", (square(5) != 25) ? true : false);
  {
    using namespace math;
    checks.fail_if("cube", (cube(2) != 8) ? true : false);
  }
  checks.fail_if("hidden", (hidden != 42 || helper() != 43) ? true : false);
  checks.fail_if("lib-version", (lib::version() != 2) ? true : false);
  checks.fail_if("lib-v1-version", (lib::v1::version() != 1 || lib::v2::version() != 2) ? true : false);
  namespace d = md;
  checks.fail_if("d-twice", (d::twice(1) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
