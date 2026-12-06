// CHECKS: low-bit middle-bit high-bit narrowed-wide-operand
#include "../coverage-checks.h"
// GNU __builtin_clz with volatile loads, including implicit width conversion.
// EXIT: 0
extern "C" int witness() {
  volatile unsigned int low = 1u;
  volatile unsigned int middle = 0x10000u;
  volatile unsigned int high = 0x80000000u;
  volatile unsigned long long wide = 0x8000000000000100ULL;

  ycxx_test::Checks<4> checks;
  checks.check("low-bit", __builtin_clz(low) == 31);
  checks.check("middle-bit", __builtin_clz(middle) == 15);
  checks.check("high-bit", __builtin_clz(high) == 0);
  checks.check("narrowed-wide-operand", __builtin_clz(wide) == 23);
  checks.report();
  return checks.passed() ? 0 : 1;
}

int main() { return witness(); }
