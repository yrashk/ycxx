// CHECKS: call-2 call-2-2 call-10 call-long call-ref-3 call-ref-20
#include "../coverage-checks.h"
// ι (#313): a template parameter of pointer-to-function type is the target of an overload set
// given as its template argument ([over.over], [temp.arg.nontype], [expr.call]).
// EXIT: 0
int f(int x) { return x + 1; }
int f(long x) { return static_cast<int>(x) + 2; }
int g(int x) { return x * 10; }

template <int (*F)(int)> int call() { return F(1); }
template <int (*F)(long)> int call_long(long v) { return F(v); }
template <int (&R)(int)> int call_ref() { return R(2); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("call-2", (call<f>() != 2) ? true : false);
  checks.fail_if("call-2-2", (call<&f>() != 2) ? true : false);
  checks.fail_if("call-10", (call<g>() != 10) ? true : false);
  checks.fail_if("call-long", (call_long<f>(5) != 7) ? true : false);
  checks.fail_if("call-ref-3", (call_ref<f>() != 3) ? true : false);
  checks.fail_if("call-ref-20", (call_ref<g>() != 20) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
