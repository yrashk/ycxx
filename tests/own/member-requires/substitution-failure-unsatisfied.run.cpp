// CHECKS: probe-3 probe-negative-1 probe-negative-1-2 probe-1 probe-0
#include "../coverage-checks.h"
// #1417 [temp.constr.atomic], [temp.inst], [over.match.viable]: when substituting T into a
// member's requires-clause forms an invalid type or expression, the constraint is not
// satisfied (not ill-formed); the member is simply not viable and another overload is used.
// XFAIL: ycxx a call to an overloaded static member instantiates the unselected overloads' bodies (#1461)
struct WithValue { static constexpr int value = 3; using type = long; };
struct Without {};

template<class T>
struct Probe {
  static int f() requires (T::value > 0) { return T::value; }
  static int f() requires (!requires { T::value; }) { return -1; }

  static int g() requires (sizeof(typename T::type) > 1) { return 1; }
  static int g() { return 0; }
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("probe-3", (Probe<WithValue>::f() != 3) ? true : false);
  checks.fail_if("probe-negative-1", (Probe<Without>::f() != -1) ? true : false);
  checks.fail_if("probe-negative-1-2", (Probe<int>::f() != -1) ? true : false);
  checks.fail_if("probe-1", (Probe<WithValue>::g() != 1) ? true : false);
  checks.fail_if("probe-0", (Probe<Without>::g() != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
