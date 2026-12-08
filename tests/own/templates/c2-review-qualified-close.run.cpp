// CHECKS: bb-v-v b
#include "../coverage-checks.h"
// ζ c2 (#88), from the step's review: `>>` closing a qualified template-id's list and its
// enclosing one, and before `::` ([temp.names]/4).
// EXIT: 0
namespace N { template<class T> struct Box { T v; }; }
template<class T> struct B { T v; static int s() { return 3; } };
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  N::Box<N::Box<int>> bb{{3}};
  checks.fail_if("bb-v-v", (bb.v.v != 3) ? true : false);
  checks.fail_if("b", (B<B<int>>::s() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
