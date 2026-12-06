// CHECKS: s-bytes s-other s-tag
#include "../coverage-checks.h"
// Local classes (#117), spec-only: naming an enclosing automatic variable in an unevaluated
// operand (sizeof, decltype) from a local class is not an odr-use and is allowed
// ([basic.def.odr], [expr.context], [class.local]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  double big[5] = {};
  char c = 'a';
  struct S {
    static unsigned long bytes() { return sizeof(big); }
    unsigned long other() const { return sizeof c + sizeof(decltype(big[0])); }
    decltype(c) tag = 'z';
  };
  checks.fail_if("s-bytes", (S::bytes() != 5 * sizeof(double)) ? true : false);
  S s;
  checks.fail_if("s-other", (s.other() != 1 + sizeof(double)) ? true : false);
  checks.fail_if("s-tag", (s.tag != 'z') ? true : false);
  big[0] = c;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
