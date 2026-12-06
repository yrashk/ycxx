// CHECKS: ctzg-0 ctzg-2 ctzg-2-2
#include "../coverage-checks.h"
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  volatile unsigned int one = 1u;
  volatile unsigned int odd = 21u;
  volatile unsigned int multiple_bits = 12u;
  volatile unsigned int high_bit = 1u << 31;

  checks.fail_if("ctzg-0", (__builtin_ctzg(one) != 0 || __builtin_ctzg(odd) != 0) ? true : false);
  checks.fail_if("ctzg-2", (__builtin_ctzg(multiple_bits) != 2 || __builtin_ctzg(high_bit) != 31) ? true : false);

  unsigned int value = multiple_bits;
  checks.fail_if("ctzg-2-2", (__builtin_ctzg(value++) != 2 || value != 13u) ? true : false);

  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
