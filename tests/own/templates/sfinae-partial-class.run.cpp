// CHECKS: pick-2 pick-1 pick-1-2
#include "../coverage-checks.h"
// #263: deduce T from the first argument, then substitute it into the second.
// An invalid expression in the argument list removes the partial specialization
// ([temp.spec.partial.match], [temp.deduct.general]).
// EXIT: 0
template<class T, class = void> struct Pick {
  int value() { return 1; }
};

template<class T> struct Pick<T, decltype((void)T::probe())> {
  int value() { return 2; }
};

struct Valid { static int probe(); };
struct Missing {};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("pick-2", (Pick<Valid>{}.value() != 2) ? true : false);
  checks.fail_if("pick-1", (Pick<Missing>{}.value() != 1) ? true : false);
  checks.fail_if("pick-1-2", (Pick<int>{}.value() != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
