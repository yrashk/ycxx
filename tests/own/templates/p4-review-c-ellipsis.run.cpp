// CHECKS: v-result k-result
#include "../coverage-checks.h"
// ζ p4 (#88), from the step's review: a C ellipsis after a function parameter pack, and after a
// named parameter without a comma ([dcl.fct]/3).
// EXIT: 0
template<class... Ts> int v(Ts......) { return sizeof...(Ts); }
int k(int x...) { return x; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("v-result", bool(v(1, 2) == 2));
  checks.check("k-result", bool(k(3, 4) == 3));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
