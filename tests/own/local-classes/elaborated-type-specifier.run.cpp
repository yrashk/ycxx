// CHECKS: first second
#include "../coverage-checks.h"
// Local classes (#117), spec-only: an elaborated-type-specifier `struct Later` in a block declaration,
// when lookup finds nothing, declares a new class in that block; it is completed later in the same
// block, and another block can declare its own `Later` ([dcl.type.elab], [basic.scope.pdecl],
// [class.local]).
int first() {
  struct Later* p = nullptr;
  if (p != nullptr) return -1;
  struct Later { int v; };
  Later obj{7};
  p = &obj;
  return p->v;
}

int second() {
  struct Later* p = nullptr;
  struct Later {
    long a;
    long b;
  } obj{3, 4};
  p = &obj;
  if (sizeof(Later) != 2 * sizeof(long)) return -1;
  return static_cast<int>(p->a + p->b);
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("first", (first() != 7) ? true : false);
  checks.fail_if("second", (second() != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
