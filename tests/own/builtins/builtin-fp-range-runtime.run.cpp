// REQUIRES: run
// Native classification and comparison of float, double and long double values (#1625).
volatile double vd[] = {__builtin_nan(""), -__builtin_inf(), 1.5, 0x1p-1074, -0.0};
volatile float vf[] = {__builtin_nanf(""), __builtin_inff(), -1.5f, 0x1p-149f, 0.0f};
volatile long double vl[] = {__builtin_nanl(""), __builtin_infl(), 1.5L, 0x1p-16445L, -0.0L};

int main() {
  // NaN, infinite, normal, subnormal, zero.
  for (int i = 0; i < 5; ++i) {
    const double d = vd[i];
    const float f = vf[i];
    const long double l = vl[i];
    if (__builtin_fpclassify(0, 1, 2, 3, 4, d) != i) return 10 + i;
    if (__builtin_fpclassify(0, 1, 2, 3, 4, f) != i) return 20 + i;
#if __LDBL_MANT_DIG__ == 64
    if (__builtin_fpclassify(0, 1, 2, 3, 4, l) != i) return 30 + i;
#endif
    if ((__builtin_isinf(d) != 0) != (i == 1) || (__builtin_isinf(f) != 0) != (i == 1) || (__builtin_isinf(l) != 0) != (i == 1)) return 40 + i;
    if ((__builtin_isfinite(d) != 0) != (i >= 2) || (__builtin_isfinite(l) != 0) != (i >= 2)) return 50 + i;
    if ((__builtin_isnormal(d) != 0) != (i == 2) || (__builtin_isnormal(f) != 0) != (i == 2)) return 60 + i;
  }
  const double nan = vd[0], one = vd[2];
  if (!__builtin_isgreater(one, vd[4]) || __builtin_isgreater(nan, one) || __builtin_isgreater(one, one)) return 70;
  if (!__builtin_isgreaterequal(one, one) || __builtin_isgreaterequal(one, nan)) return 71;
  if (!__builtin_isless(vf[2], one) || __builtin_isless(nan, vl[2])) return 72;
  if (!__builtin_islessequal(one, vl[2]) || __builtin_islessequal(nan, nan)) return 73;
  if (!__builtin_islessgreater(one, vd[1]) || __builtin_islessgreater(one, one) || __builtin_islessgreater(nan, one)) return 74;
  if (!__builtin_isunordered(nan, one) || !__builtin_isunordered(vl[0], one) || __builtin_isunordered(one, vd[1])) return 75;
  // Each operand is evaluated once.
  int calls = 0;
  auto next = [&] { ++calls; return vd[2]; };
  if (__builtin_fpclassify(0, 1, 2, 3, 4, next()) != 2 || !__builtin_isnormal(next()) || !__builtin_islessequal(next(), next()) || calls != 4) return 80;
  return 0;
}
