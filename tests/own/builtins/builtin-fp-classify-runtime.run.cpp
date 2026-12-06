// CHECKS: issignaling isnan
#include "../coverage-checks.h"
// REQUIRES: run
// Native classification of float and double values, each operand evaluated once.
volatile double vd[] = {1.0, -0.0, __builtin_inf(), __builtin_nan(""), -__builtin_nan("")};
volatile float vf[] = {1.0f, -0.0f, __builtin_inff(), __builtin_nanf(""), -__builtin_nanf("")};
volatile unsigned long long signaling_bits = 0x7ff0000000000001ULL;
volatile unsigned int signaling_bits_f = 0x7fa00000u;

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    int expect_nan[] = {0, 0, 0, 1, 1};
    int expect_sign[] = {0, 1, 0, 0, 1};
    for (int i = 0; i < 5; ++i) {
        double d = vd[i];
        float f = vf[i];
        if ((__builtin_isnan(d) != 0) != expect_nan[i]) return 10 + i;
        if ((__builtin_isnan(f) != 0) != expect_nan[i]) return 20 + i;
        if ((__builtin_signbit(d) != 0) != expect_sign[i]) return 30 + i;
        if ((__builtin_signbit(f) != 0) != expect_sign[i]) return 40 + i;
        if (__builtin_issignaling(d) || __builtin_issignaling(f)) return 50 + i;
    }
    unsigned long long bits = signaling_bits;
    double snan = __builtin_bit_cast(double, bits);
    unsigned int bits_f = signaling_bits_f;
    float snan_f = __builtin_bit_cast(float, bits_f);
    checks.fail_if("issignaling", (!__builtin_issignaling(snan) || !__builtin_issignaling(snan_f)) ? true : false);
    int calls = 0;
    auto next = [&] { ++calls; return vd[3]; };
    checks.fail_if("isnan", (!__builtin_isnan(next()) || calls != 1) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
