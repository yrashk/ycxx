// CHECKS: pick-2 pick-1 pick-1-2
#include "../coverage-checks.h"
// #263: a dependent type in a variable partial specialization must substitute
// successfully and match the supplied type ([temp.spec.partial.match], [temp.deduct.general]).
// EXIT: 0
template<class T, class U> constexpr int pick = 1;
template<class T> constexpr int pick<T, typename T::result> = 2;

struct Valid { using result = int; };
struct Missing {};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("pick-2", (pick<Valid, int> != 2) ? true : false);
  checks.fail_if("pick-1", (pick<Valid, long> != 1) ? true : false);
  checks.fail_if("pick-1-2", (pick<Missing, int> != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
