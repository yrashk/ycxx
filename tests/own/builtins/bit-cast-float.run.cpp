// CHECKS: bits bit-cast-1 f-result bit-cast-0x40490fdbu
#include "../coverage-checks.h"
// [bit.cast]: native moves between the floating and general register files.
volatile double source_double = -1.5;
volatile unsigned int source_bits = 0x40490fdbu;

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    double d = source_double;
    unsigned long long bits = __builtin_bit_cast(unsigned long long, d);
    checks.fail_if("bits", (bits != 0xbff8000000000000ULL) ? true : false);
    checks.fail_if("bit-cast-1", (__builtin_bit_cast(double, bits ^ (1ULL << 63)) != 1.5) ? true : false);
    unsigned int f_bits = source_bits;
    float f = __builtin_bit_cast(float, f_bits);
    checks.fail_if("f-result", (f < 3.14159f || f > 3.14160f) ? true : false);
    const int final_status = __builtin_bit_cast(unsigned int, f) == 0x40490fdbu ? 0 : 4;
    checks.check("bit-cast-0x40490fdbu", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
