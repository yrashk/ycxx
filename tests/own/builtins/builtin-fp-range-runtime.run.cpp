// CHECKS: classify-double classify-float classify-x87@x86_64 infinity finite normal
// CHECKS: greater greater-equal less less-equal less-greater unordered single-evaluation
#include "../coverage-checks.h"
// REQUIRES: run
// Native classification and comparison of float, double and long double values (#1625).
volatile double vd[] = {__builtin_nan(""), -__builtin_inf(), 1.5, 0x1p-1074, -0.0};
volatile float vf[] = {__builtin_nanf(""), __builtin_inff(), -1.5f, 0x1p-149f, 0.0f};
volatile long double vl[] = {__builtin_nanl(""), __builtin_infl(), 1.5L, 0x1p-16445L, -0.0L};

int main() {
#if __LDBL_MANT_DIG__ == 64
  ycxx_test::Checks<13> checks;
#else
  ycxx_test::Checks<12> checks;
#endif
  // NaN, infinite, normal, subnormal, zero.
  for (int i = 0; i < 5; ++i) {
    const double d = vd[i];
    const float f = vf[i];
    const long double l = vl[i];
    checks.check("classify-double", __builtin_fpclassify(0, 1, 2, 3, 4, d) == i);
    checks.check("classify-float", __builtin_fpclassify(0, 1, 2, 3, 4, f) == i);
#if __LDBL_MANT_DIG__ == 64
    checks.check("classify-x87", __builtin_fpclassify(0, 1, 2, 3, 4, l) == i);
#endif
    checks.check("infinity", (__builtin_isinf(d) != 0) == (i == 1)
                          && (__builtin_isinf(f) != 0) == (i == 1)
                          && (__builtin_isinf(l) != 0) == (i == 1));
    checks.check("finite", (__builtin_isfinite(d) != 0) == (i >= 2)
                        && (__builtin_isfinite(l) != 0) == (i >= 2));
    checks.check("normal", (__builtin_isnormal(d) != 0) == (i == 2)
                        && (__builtin_isnormal(f) != 0) == (i == 2));
  }
  const double nan = vd[0], one = vd[2];
  checks.check("greater", __builtin_isgreater(one, vd[4]) && !__builtin_isgreater(nan, one) && !__builtin_isgreater(one, one));
  checks.check("greater-equal", __builtin_isgreaterequal(one, one) && !__builtin_isgreaterequal(one, nan));
  checks.check("less", __builtin_isless(vf[2], one) && !__builtin_isless(nan, vl[2]));
  checks.check("less-equal", __builtin_islessequal(one, vl[2]) && !__builtin_islessequal(nan, nan));
  checks.check("less-greater", __builtin_islessgreater(one, vd[1]) && !__builtin_islessgreater(one, one) && !__builtin_islessgreater(nan, one));
  checks.check("unordered", __builtin_isunordered(nan, one) && __builtin_isunordered(vl[0], one) && !__builtin_isunordered(one, vd[1]));
  // Each operand is evaluated once.
  int calls = 0;
  auto next = [&] { ++calls; return vd[2]; };
  checks.check("single-evaluation", __builtin_fpclassify(0, 1, 2, 3, 4, next()) == 2
                                 && __builtin_isnormal(next())
                                 && __builtin_islessequal(next(), next()) && calls == 4);
  checks.report();
  return checks.passed() ? 0 : 1;
}
