// CHECKS: cfirst-f-42 cfirst-f-43 cxx-first-g-44 cxx-first-g-45 unrelated-f unrelated-g
#include "../coverage-checks.h"
// The corresponding overload determines inherited linkage ([basic.scope.scope], #455).
namespace CFirst {
extern "C" int f(int);
long f(long x) { return x + 3; }
int f(int x) { return x + 2; }
}
namespace CxxFirst {
long g(long x) { return x + 4; }
extern "C" int g(int);
int g(int x) { return x + 5; }
}
namespace Unrelated {
int f(int x) { return x + 6; }
int g(int x) { return x + 7; }
}
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.check("cfirst-f-42", bool(CFirst::f(40) == 42));
  checks.check("cfirst-f-43", bool(CFirst::f(40L) == 43));
  checks.check("cxx-first-g-44", bool(CxxFirst::g(40L) == 44));
  checks.check("cxx-first-g-45", bool(CxxFirst::g(40) == 45));
  checks.check("unrelated-f", bool(Unrelated::f(40) == 46));
  checks.check("unrelated-g", bool(Unrelated::g(40) == 47));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
