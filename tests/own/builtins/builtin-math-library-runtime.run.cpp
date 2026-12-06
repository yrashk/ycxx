// CHECKS: acosl sqrtl floorl fmal frexpl modfl ldexpl lroundl remquol copysignl nexttowardf powl
// CHECKS: n-value
#include "../coverage-checks.h"
// REQUIRES: run
// The <math.h> builtins call the C library's functions (#1625), for long double too.
volatile long double one_l = 1.0L, four_l = 4.0L, x_l = 6.5L;
volatile double one = 1.0, x = 6.5;
volatile float one_f = 1.0f, x_f = 6.5f;

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  checks.fail_if("acosl", (__builtin_acosl(one_l) != 0.0L || __builtin_acos(one) != 0.0 || __builtin_acosf(one_f) != 0.0f) ? true : false);
  checks.fail_if("sqrtl", (__builtin_sqrtl(four_l) != 2.0L) ? true : false);
  checks.fail_if("floorl", (__builtin_floorl(x_l) != 6.0L || __builtin_ceil(x) != 7.0 || __builtin_truncf(-x_f) != -6.0f) ? true : false);
  checks.fail_if("fmal", (__builtin_fmal(x_l, 2.0L, one_l) != 14.0L || __builtin_fmaxl(x_l, 7.0L) != 7.0L) ? true : false);
  int e = 0;
  checks.fail_if("frexpl", (__builtin_frexpl(x_l, &e) != 0.8125L || e != 3) ? true : false);
  long double whole = 0;
  checks.fail_if("modfl", (__builtin_modfl(x_l, &whole) != 0.5L || whole != 6.0L) ? true : false);
  checks.fail_if("ldexpl", (__builtin_ldexpl(one_l, 70) != 1180591620717411303424.0L) ? true : false);
  checks.fail_if("lroundl", (__builtin_lroundl(x_l) != 7 || __builtin_llrint(x) != 6 || __builtin_ilogbl(x_l) != 2) ? true : false);
  int q = 0;
  checks.fail_if("remquol", (__builtin_remquol(x_l, 2.0L, &q) != 0.5L || (q & 7) != 3) ? true : false);
  checks.fail_if("copysignl", (__builtin_copysignl(x_l, -1.0L) != -6.5L || __builtin_hypotl(3.0L, four_l) != 5.0L) ? true : false);
  checks.fail_if("nexttowardf", (__builtin_nexttowardf(one_f, 2.0L) <= 1.0f || __builtin_scalblnl(one_l, 3L) != 8.0L) ? true : false);
  checks.fail_if("powl", (__builtin_powl(2.0L, 64.0L) != 18446744073709551616.0L) ? true : false);
  // A payload that is not a string literal calls the C library's nan, nanf or nanl.
  const char* volatile tag = "";
  const char* payload = tag;
  const double n = __builtin_nan(payload);
  const float nf = __builtin_nanf(payload);
  const long double nl = __builtin_nanl(payload);
  checks.fail_if("n-value", (n == n || nf == nf || nl == nl) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
