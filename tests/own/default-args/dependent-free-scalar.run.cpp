// CHECKS: add pick
#include "../coverage-checks.h"
// EXIT: 0
template<class T>
T add(T x, T y = T(5)) { return x + y; }

template<class T>
int pick(int value = T::value) { return value; }

struct WithValue { static constexpr int value = 8; };
struct WithoutValue {};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("add", (add(1) != 6 || add('a') != 'a' + 5 || add<long>(3) != 8L) ? true : false);
  checks.fail_if("pick", (pick<WithoutValue>(4) != 4 || pick<WithValue>() != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
