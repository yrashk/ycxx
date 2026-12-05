// #1293: a GNU compare-exchange whose failure order is stronger than its success order, which
// C++17 allows (P0418R2) and GCC and Clang accept. libycxx's mutex takes a contended lock with
// `__ATOMIC_RELAXED` on success and `__ATOMIC_ACQUIRE` on failure.
// EXIT: 0
int lock_slow(int* s) {
  int cur = 1;
  if (!__atomic_compare_exchange_n(s, &cur, 2, false, __ATOMIC_RELAXED, __ATOMIC_ACQUIRE)) return cur;
  return 0;
}

int main() {
  int s = 1;
  if (lock_slow(&s) != 0 || s != 2) return 1;  // swapped
  if (lock_slow(&s) != 2 || s != 2) return 2;  // failed: the observed value
  long long l = 5, expected = 4;
  if (__atomic_compare_exchange_n(&l, &expected, 6LL, true, __ATOMIC_RELEASE, __ATOMIC_SEQ_CST) || expected != 5)
    return 3;
  if (!__atomic_compare_exchange_n(&l, &expected, 6LL, false, __ATOMIC_RELAXED, __ATOMIC_SEQ_CST) || l != 6) return 4;
  unsigned char b = 1, eb = 1;
  if (!__atomic_compare_exchange_n(&b, &eb, (unsigned char)9, false, __ATOMIC_ACQUIRE, __ATOMIC_SEQ_CST) || b != 9)
    return 5;
  short h = 3, eh = 3;
  if (!__atomic_compare_exchange_n(&h, &eh, short(4), false, __ATOMIC_CONSUME, __ATOMIC_ACQUIRE) || h != 4) return 6;
  return 0;
}
