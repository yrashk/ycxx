// CHECKS: outer-inner-g gnu-deeper-k
#include "../coverage-checks.h"
// #153, ι (#337): attributes in a namespace definition are not names ([namespace.def]/1,
// [dcl.attr.grammar]); a nested definition reopens an attributed namespace.
// EXIT: 0
namespace [[maybe_unused]] outer { int f() { return 1; } }
namespace outer::inner { int g() { return f() + 1; } }
namespace __attribute__((visibility("default"))) gnu { int h() { return 3; } }
namespace gnu::deeper { int k() { return h() + 1; } }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("outer-inner-g", bool(outer::inner::g() == 2));
  checks.check("gnu-deeper-k", bool(gnu::deeper::k() == 4));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
