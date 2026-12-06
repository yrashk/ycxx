// CHECKS: twice quad-12 quad-8-l mix-10 mix-14-l cube-27 cube-negative-8-l cube-explicit
// CHECKS: power-of-two-1024 power-of-two-1
#include "../coverage-checks.h"
// ζ f1 (#88): templates calling templates: deduction inside a template body from a dependent
// argument, nested calls, an explicit prefix with the rest deduced from a dependent argument,
// and a template parameter passed on as an explicit argument ([temp.inst], [temp.deduct.call],
// [temp.arg.explicit]).
// EXIT: 0
template<class T>
T twice(T x) { return x + x; }

template<class T>
T quad(T x) { return twice(twice(x)); }

template<class T, class U>
T mix(T a, U b) { return twice(a) + quad(b); }

template<int N, class T>
T power(T x) {
  T r = 1;
  for (int i = 0; i < N; ++i) r = r * x;
  return r;
}

template<class T>
T cube(T x) { return power<3>(x); }

template<class T>
T cube_explicit(T x) { return power<3, T>(x); }

template<int N>
int power_of_two() { return power<N>(2); }

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  checks.fail_if("twice", (twice(4) != 8) ? true : false);
  checks.fail_if("quad-12", (quad(3) != 12) ? true : false);
  checks.fail_if("quad-8-l", (quad(2L) != 8L) ? true : false);
  checks.fail_if("mix-10", (mix(1, 2L) != 10) ? true : false);
  checks.fail_if("mix-14-l", (mix(1L, '\3') != 14L) ? true : false);
  checks.fail_if("cube-27", (cube(3) != 27) ? true : false);
  checks.fail_if("cube-negative-8-l", (cube(-2L) != -8L) ? true : false);
  checks.fail_if("cube-explicit", (cube_explicit(4) != 64) ? true : false);
  checks.fail_if("power-of-two-1024", (power_of_two<10>() != 1024) ? true : false);
  checks.fail_if("power-of-two-1", (power_of_two<0>() != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
