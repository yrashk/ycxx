// CHECKS: lock-slow-0 lock-slow-2 atomic-compare-exchange-n-5 atomic-compare-exchange-n-6
// CHECKS: atomic-compare-exchange-n-9 atomic-compare-exchange-n-4
#include "../coverage-checks.h"
// #1293: a GNU compare-exchange whose failure order is stronger than its success order, which
// C++17 allows (P0418R2) and GCC and Clang accept. libycxx's mutex takes a contended lock with
// `__ATOMIC_RELAXED` on success and `__ATOMIC_ACQUIRE` on failure.
// EXIT: 0
int lock_slow(int* s) {
  int cur = 1;
  if (!__atomic_compare_exchange_n(s, &cur, 2, false, __ATOMIC_RELAXED, __ATOMIC_ACQUIRE)) return cur;
  return 0;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int s = 1;
  checks.fail_if("lock-slow-0", (lock_slow(&s) != 0 || s != 2) ? true : false);  // swapped
  checks.fail_if("lock-slow-2", (lock_slow(&s) != 2 || s != 2) ? true : false);  // failed: the observed value
  long long l = 5, expected = 4;
  checks.fail_if("atomic-compare-exchange-n-5", (__atomic_compare_exchange_n(&l, &expected, 6LL, true, __ATOMIC_RELEASE, __ATOMIC_SEQ_CST) || expected != 5) ? true : false);
  checks.fail_if("atomic-compare-exchange-n-6", (!__atomic_compare_exchange_n(&l, &expected, 6LL, false, __ATOMIC_RELAXED, __ATOMIC_SEQ_CST) || l != 6) ? true : false);
  unsigned char b = 1, eb = 1;
  checks.fail_if("atomic-compare-exchange-n-9", (!__atomic_compare_exchange_n(&b, &eb, (unsigned char)9, false, __ATOMIC_ACQUIRE, __ATOMIC_SEQ_CST) || b != 9) ? true : false);
  short h = 3, eh = 3;
  checks.fail_if("atomic-compare-exchange-n-4", (!__atomic_compare_exchange_n(&h, &eh, short(4), false, __ATOMIC_CONSUME, __ATOMIC_ACQUIRE) || h != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
