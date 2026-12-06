// CHECKS: apply-25 apply-negative-5 apply-9 apply-ptr-16 apply-ptr-42-l apply-twice-16
// CHECKS: apply-twice-7
#include "../coverage-checks.h"
// ζ f1 (#88): a function argument for a parameter of type T taken by value decays to a pointer
// to function, and T can be deduced from the parameter and return types of a pointer to function
// ([temp.deduct.call], [temp.deduct.type]).
// EXIT: 0
int square(int x) { return x * x; }
int negate(int x) { return -x; }
long twice(long x) { return x + x; }

template<class F>
int apply(F f, int x) { return f(x); }

template<class T>
T apply_ptr(T (*f)(T), T x) { return f(x); }

template<class F>
int apply_twice(F f, int x) {
  F g = f;
  return g(f(x));
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("apply-25", (apply(square, 5) != 25) ? true : false);
  checks.fail_if("apply-negative-5", (apply(negate, 5) != -5) ? true : false);
  checks.fail_if("apply-9", (apply(&square, 3) != 9) ? true : false);
  checks.fail_if("apply-ptr-16", (apply_ptr(square, 4) != 16) ? true : false);
  checks.fail_if("apply-ptr-42-l", (apply_ptr(twice, 21L) != 42L) ? true : false);
  checks.fail_if("apply-twice-16", (apply_twice(square, 2) != 16) ? true : false);
  checks.fail_if("apply-twice-7", (apply_twice(negate, 7) != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
