// CHECKS: a-distinct-42 b-distinct a-distinct
#include "../coverage-checks.h"
// C++ namespace functions retain distinct identities ([basic.link], #446).
namespace A { int distinct(int x) { return x + 2; } }
namespace B { int distinct(int x) { return x + 3; } }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.check("a-distinct-42", bool(A::distinct(40) == 42));
  checks.check("b-distinct", bool(B::distinct(40) == 43));
  checks.check("a-distinct", bool(&A::distinct != &B::distinct));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
