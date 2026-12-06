// CHECKS: a-same-function b-same-function via-a via-b
#include "../coverage-checks.h"
// C-linkage declarations in distinct namespaces name one function ([dcl.link], #446).
namespace A { extern "C" int same_function(int); }
namespace B { extern "C" int same_function(int); }
extern "C" int same_function(int x) { return x + 2; }
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  using Pointer = decltype(&A::same_function);
  Pointer volatile via_a = &A::same_function;
  Pointer volatile via_b = &B::same_function;
  Pointer volatile global = &::same_function;
  checks.check("a-same-function", bool(A::same_function(40) == 42));
  checks.check("b-same-function", bool(B::same_function(40) == 42));
  checks.check("via-a", bool(via_a == via_b));
  checks.check("via-b", bool(via_b == global));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
