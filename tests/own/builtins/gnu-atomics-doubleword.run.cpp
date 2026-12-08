// CHECKS: load-and-store wrapping-fetch-add wrapping-subtract and-fetch fetch-or xor-fetch
// CHECKS: exchange signed-add failed-compare-exchange successful-compare-exchange
// CHECKS: mutable-atomic-member
#include "../coverage-checks.h"
// GNU __atomic builtins on naturally aligned 8-byte integers: `size_t` (locale::id's lazily
// assigned index), `long` (istream's gcount) and `long long`, with each memory order
// ([atomics.order]; docs/EXTENSIONS.md).
// EXIT: 0
using size_t = decltype(sizeof 0);
static_assert(__atomic_always_lock_free(8, nullptr) && __atomic_always_lock_free(sizeof(long), 0));

// The lazily assigned index of locale::id: a const member reading a mutable word.
struct Id {
  size_t index() const {
    size_t i = __atomic_load_n(&index_, __ATOMIC_ACQUIRE);
    return i != 0 ? i : assign();
  }
  size_t assign() const {
    size_t expected = 0;
    __atomic_compare_exchange_n(&index_, &expected, 42, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    return __atomic_load_n(&index_, __ATOMIC_ACQUIRE);
  }
  mutable size_t index_ = 0;
};

using Coverage = ycxx_test::Checks<11>;

int exercise(Coverage& checks) {
  constexpr unsigned long long big = 0x8123456789abcdefull;
  unsigned long long word = 0;
  __atomic_store_n(&word, big, __ATOMIC_SEQ_CST);
  if (checks.fail_if("load-and-store", __atomic_load_n(&word, __ATOMIC_RELAXED) != big))
    return 1;
  if (checks.fail_if("wrapping-fetch-add", __atomic_fetch_add(&word, 0x7edcba9876543211ull, __ATOMIC_ACQ_REL) != big || word != 0))
    return 2;
  if (checks.fail_if("wrapping-subtract", __atomic_sub_fetch(&word, 1, __ATOMIC_SEQ_CST) != ~0ull))
    return 3;  // wraps at 64 bits
  if (checks.fail_if("and-fetch", __atomic_and_fetch(&word, big, __ATOMIC_ACQUIRE) != big))
    return 4;
  if (checks.fail_if("fetch-or", __atomic_fetch_or(&word, 0x10ull, __ATOMIC_RELEASE) != big || word != (big | 0x10)))
    return 5;
  if (checks.fail_if("xor-fetch", __atomic_xor_fetch(&word, big, __ATOMIC_RELAXED) != 0x10))
    return 6;
  if (checks.fail_if("exchange", __atomic_exchange_n(&word, big, __ATOMIC_SEQ_CST) != 0x10))
    return 7;

  long count = 0;
  __atomic_store_n(&count, -3, __ATOMIC_RELAXED);
  if (checks.fail_if("signed-add", __atomic_add_fetch(&count, 1, __ATOMIC_RELAXED) != -2))
    return 11;
  long expected = 5;
  if (checks.fail_if("failed-compare-exchange", __atomic_compare_exchange_n(&count, &expected, 9, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)))
    return 12;
  if (checks.fail_if("failed-compare-exchange", expected != -2))
    return 13;
  if (checks.fail_if("successful-compare-exchange", !__atomic_compare_exchange_n(&count, &expected, 1L << 40, true, __ATOMIC_RELEASE, __ATOMIC_RELAXED)))
    return 14;
  if (checks.fail_if("successful-compare-exchange", __atomic_load_n(&count, __ATOMIC_ACQUIRE) != 1L << 40))
    return 15;

  const Id id;
  if (checks.fail_if("mutable-atomic-member", id.index() != 42 || id.index() != 42 || id.index_ != 42))
    return 21;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
